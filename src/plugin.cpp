#include <plugin.h>
#include <workspace.h>
#include <virtualdesktops.h>
#include <window.h>
#include <core/output.h>
#include <KGlobalAccel>
#include <KConfigGroup>
#include <KSharedConfig>
#include <QtDBus>
#include <QAction>
#include <QTimer>
#include "layout.hpp"
#include "ipc.hpp"
#include <deque>
#include <QPointer>
#include <QJsonDocument>
#include <QJsonObject>
#include <optional>
#include <map>

using namespace KWin;
namespace
{
using namespace strata;
struct Desk {
    Layout state;
    std::deque<Layout> past, future;
    bool initialized = false;
    void save()
    {
        if (past.size() >= 24)
            past.pop_front();
        past.push_back(state);
        future.clear();
    }
};
struct Client {
    QPointer<Window> w;
    Id id = 0;
    bool parked = false, excluded = false;
    std::optional<RectF> original;
};
QString keyFor(LogicalOutput *o)
{
    auto *manager = VirtualDesktopManager::self();
    auto *desktop = manager ? manager->currentDesktop(o) : nullptr;
    return (desktop ? desktop->id() : QString("default")) + "@" + o->name();
}
QString label(Mode m)
{
    return QString::fromStdString(modes.at(m));
}
bool allowed(Window *w)
{
    return w && !w->isDeleted() && w->isClient() && w->isNormalWindow() && !w->isInternal() &&
           !w->isPictureInPicture() && !w->isUnmanaged() && !w->isTransient() && !w->isSpecialWindow() &&
           !w->isPopupWindow() && !w->isDialog() && !w->skipSwitcher() && !w->isOnAllDesktops() &&
           w->desktops().size() == 1 && w->isResizable() && w->isMovable();
}
bool freeToMove(Window *w)
{
    return !w->isFullScreen() && !w->isRequestedFullScreen() &&
           w->requestedMaximizeMode() == MaximizeRestore && w->maximizeMode() == MaximizeRestore &&
           !w->isInteractiveMove() && !w->isInteractiveResize();
}
class Controller final : public Plugin
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.stratawm.Control1")
    std::map<Window *, Client> windows;
    std::map<QString, Desk> desks;
    Id serial = 0;
    QTimer refresh, flush;
    KSharedConfigPtr config = KSharedConfig::openConfig("stratarc", KConfig::SimpleConfig);
    strata::Options opts;
    QStringList exclusions;
    bool remember = false, paused = false;
    QString lastStatus;
    QPointer<Window> scratch;
    bool scratchAbove = false;
    void unpin()
    {
        if (scratch && !scratch->isDeleted()) {
            auto it = windows.find(scratch.data());
            if (it != windows.end())
                display(it->second);
            if (scratch)
                scratch->setKeepAbove(scratchAbove);
        }
        scratch.clear();
    }
    QString toggleScratch(LogicalOutput *o)
    {
        if (!scratch || scratch->isDeleted() || !windows.contains(scratch.data()))
            return "error: no scratchpad";
        auto &c = windows.at(scratch.data());
        if (!scratch->isMinimized() && scratch->isOnCurrentDesktop() && scratch->output() == o &&
            workspace()->activeWindow() == scratch) {
            c.parked = true;
            scratch->setMinimized(true);
        } else {
            auto vd = VirtualDesktopManager::self()->currentDesktop(o);
            if (!vd || !scratch->isOnCurrentActivity())
                return "error: scratchpad unavailable on this activity";
            if (!scratch->isOnDesktop(vd))
                scratch->setDesktops({vd});
            if (scratch->output() != o)
                scratch->sendToOutput(o);
            c.parked = false;
            scratch->setMinimized(false);
            scratch->setKeepAbove(true);
            workspace()->activateWindow(scratch);
        }
        schedule();
        return "ok";
    }
    void schedule()
    {
        if (!refresh.isActive())
            refresh.start();
    }
    void read()
    {
        config->reparseConfiguration();
        KConfigGroup g(config, "General");
        opts.inner = std::clamp(g.readEntry("Inner", 8), 0, 64);
        opts.outer = std::clamp(g.readEntry("Outer", 8), 0, 64);
        opts.column = std::clamp(g.readEntry("Column", 47), 20, 100);
        opts.ratio = std::clamp(g.readEntry("Master", 55), 20, 80);
        opts.smart = g.readEntry("Smart", true);
        remember = g.readEntry("Remember", false);
        exclusions = g.readEntry("Exclude", QString("org.kde.kcalc,org.kde.systemsettings,steam"))
                         .split(',', Qt::SkipEmptyParts);
        for (auto &s : exclusions)
            s = s.trimmed();
    }
    Desk &desk(LogicalOutput *o)
    {
        auto k = keyFor(o);
        auto &d = desks[k];
        if (!d.initialized) {
            d.initialized = true;
            if (remember) {
                auto m = KConfigGroup(config, "Layouts").readEntry(k, QString()).toStdString();
                auto it = std::find(modes.begin(), modes.end(), m);
                if (it != modes.end())
                    d.state.mode = Mode(it - modes.begin());
            }
        }
        return d;
    }
    void rememberMode(LogicalOutput *o, Mode mode)
    {
        if (!remember)
            return;
        KConfigGroup(config, "Layouts").writeEntry(keyFor(o), label(mode));
        flush.start();
    }
    void watch(Window *w)
    {
        if (!w || windows.contains(w))
            return;
        windows.emplace(w, Client{w, ++serial});
        auto queue = [this] { schedule(); };
        connect(w, &Window::desktopsChanged, this, queue);
        connect(w, &Window::activitiesChanged, this, queue);
        connect(w, &Window::fullScreenChanged, this, queue);
        connect(w, &Window::maximizedChanged, this, queue);
        connect(w, &Window::outputChanged, this, queue);
        connect(w, &Window::interactiveMoveResizeFinished, this, queue);
        connect(w, &Window::minimizedChanged, this, [this, w] {
            if (auto it = windows.find(w); it != windows.end() && !w->isMinimized())
                it->second.parked = false;
            schedule();
        });
        connect(w, &QObject::destroyed, this, [this, w] {
            windows.erase(w);
            schedule();
        });
        schedule();
    }
    void display(Client &c)
    {
        if (!c.parked)
            return;
        c.parked = false;
        if (c.w && !c.w->isDeleted() && c.w->isMinimized())
            c.w->setMinimized(false);
    }
    void release(Client &c)
    {
        display(c);
        auto *w = c.w.data();
        if (!w || w->isDeleted() || !c.original || !freeToMove(w) || !w->output())
            return;
        QRectF r = *c.original;
        c.original.reset();
        QRectF bounds = workspace()->clientArea(MaximizeArea, w);
        if (bounds.isEmpty())
            return;
        r.setSize(r.size().boundedTo(bounds.size()));
        r.moveLeft(std::clamp(r.left(), bounds.left(), std::max(bounds.left(), bounds.right() - r.width())));
        r.moveTop(std::clamp(r.top(), bounds.top(), std::max(bounds.top(), bounds.bottom() - r.height())));
        w->moveResize(RectF(r));
    }
    void releaseAll()
    {
        unpin();
        for (auto &[w, c] : windows)
            release(c);
    }
    bool ignored(const Client &c) const
    {
        auto *w = c.w.data();
        return !allowed(w) || c.excluded || exclusions.contains(w->resourceClass(), Qt::CaseInsensitive);
    }
    Window *findWindow(Id id)
    {
        for (auto &[w, c] : windows)
            if (c.id == id)
                return c.w;
        return nullptr;
    }
    void arrange(LogicalOutput *o)
    {
        auto &state = desk(o).state;
        Ids ids;
        Id active = 0;
        std::map<Id, Client *> candidates;
        for (auto &[w, c] : windows) {
            if (!c.w || w->isDeleted() || w->output() != o || w == scratch)
                continue;
            if (paused || state.mode == Floating || ignored(c)) {
                if (paused || ignored(c) || (w->isOnCurrentDesktop() && w->isOnCurrentActivity()))
                    release(c);
                continue;
            }
            if (!w->isOnCurrentDesktop() || !w->isOnCurrentActivity())
                continue;
            if (!freeToMove(w) || w->isHidden() || (w->isMinimized() && !c.parked))
                continue;
            if (w == workspace()->activeWindow())
                active = c.id;
            candidates.emplace(c.id, &c);
        }
        if (paused || state.mode == Floating)
            return;
        for (auto &[id, c] : candidates)
            ids.push_back(id);
        state.sync(ids, active);
        const QRectF area = workspace()->clientArea(MaximizeArea, o);
        if (area.isEmpty())
            return;
        auto placements = state.arrange({int(std::ceil(area.x())), int(std::ceil(area.y())),
                                         int(std::floor(area.width())), int(std::floor(area.height()))},
                                        opts);
        if (placements.empty())
            return;
        for (auto &p : placements) {
            auto &c = *candidates.at(p.id);
            auto *w = c.w.data();
            if (!w || w->isDeleted())
                continue;
            display(c);
            auto r = p.rect;
            if (r.w < std::max(64.0, w->minSize().width()) || r.h < std::max(48.0, w->minSize().height())) {
                release(c);
                continue;
            }
            if (!c.original)
                c.original = w->frameGeometry();
            RectF target(r.x, r.y, r.w, r.h);
            if (w->requestedTile())
                w->requestTile(nullptr);
            if (w->moveResizeGeometry() != target)
                w->moveResize(target);
        }
        // Parking is reversible. A user's own minimized windows never enter candidates.
        for (auto &[id, c] : candidates) {
            if (!c->w || c->w->isDeleted() || c->parked || !c->w->isMinimizable())
                continue;
            if (std::ranges::none_of(placements, [&](auto &p) { return p.id == id; })) {
                c->parked = true;
                c->w->setMinimized(true);
                if (c->w && !c->w->isMinimized())
                    c->parked = false;
            }
        }
    }
    LogicalOutput *output(const QString &name)
    {
        if (name.isEmpty())
            return workspace()->activeOutput();
        for (auto o : workspace()->outputs())
            if (o->name() == name)
                return o;
        return nullptr;
    }
    QString report(LogicalOutput *o)
    {
        QJsonObject obj;
        obj["version"] = "0.1.0";
        obj["kwin"] = QString(KWIN_VERSION_STRING);
        obj["paused"] = paused;
        obj["inner"] = opts.inner;
        obj["outer"] = opts.outer;
        if (o) {
            auto &l = desk(o).state;
            obj["output"] = o->name();
            obj["desktop"] = keyFor(o).section('@', 0, 0);
            obj["mode"] = label(l.mode);
            obj["count"] = paused || l.mode == Floating ? 0 : int(l.order.size());
            obj["scratchpad"] = !scratch.isNull();
            obj["focus"] = double(l.focus);
            obj["columns"] = int(l.columns.size());
        }
        QJsonArray list;
        for (auto *display : workspace()->outputs()) {
            QJsonObject item;
            item["name"] = display->name();
            const auto &state = desk(display).state;
            item["mode"] = label(state.mode);
            item["count"] = state.mode == Floating ? 0 : int(state.order.size());
            item["desktop"] = keyFor(display).section('@', 0, 0);
            list.append(item);
        }
        obj["outputs"] = list;
        return QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact));
    }
    QString inspect(LogicalOutput *output) const
    {
        // Wayland clients do not own their global coordinates. The integration
        // test reads actual compositor frames, including the minimized state.
        std::map<Id, QJsonArray> frames;
        for (const auto &[w, c] : windows) {
            if (!c.w || !allowed(w) || w->output() != output || !w->isOnCurrentDesktop() ||
                !w->isOnCurrentActivity())
                continue;
            const auto r = w->frameGeometry();
            frames[c.id] = {r.x(), r.y(), r.width(), r.height(), w->isMinimized()};
        }
        QJsonArray rows;
        for (const auto &[id, values] : frames)
            rows.append(values);
        return QString::fromUtf8(QJsonDocument(rows).toJson(QJsonDocument::Compact));
    }
    void refreshNow()
    {
        if (!workspace())
            return;
        for (auto *o : workspace()->outputs())
            arrange(o);
        auto state = report(output({}));
        if (lastStatus != state) {
            lastStatus = state;
            Q_EMIT Changed();
        }
    }
    void shortcut(const QString &action, const QString &key = {})
    {
        auto *q = new QAction(this);
        q->setObjectName("Strata " + action);
        q->setText("Strata · " + action);
        connect(q, &QAction::triggered, this, [this, action] { Command(action, {}); });
        QList<QKeySequence> seq;
        if (!key.isEmpty())
            seq.append(QKeySequence(key));
        KGlobalAccel::self()->setDefaultShortcut(q, seq);
        KGlobalAccel::self()->setShortcut(q, seq);
    }

  public:
    Controller()
    {
        refresh.setSingleShot(true);
        refresh.setInterval(8);
        flush.setSingleShot(true);
        flush.setInterval(750);
        connect(&refresh, &QTimer::timeout, this, &Controller::refreshNow);
        connect(&flush, &QTimer::timeout, this, [this] { config->syncLater(); });
        read();
        auto *ws = workspace();
        connect(ws, &Workspace::windowAdded, this, &Controller::watch);
        connect(ws, &Workspace::windowRemoved, this, [this](Window *w) {
            windows.erase(w);
            schedule();
        });
        connect(ws, &Workspace::windowActivated, this, [this] { schedule(); });
        connect(ws, &Workspace::outputsChanged, this, [this] { schedule(); });
        connect(ws, &Workspace::activeOutputChanged, this, [this] { schedule(); });
        connect(ws, &Workspace::currentDesktopChanged, this, [this] { schedule(); });
        connect(ws, &Workspace::currentActivityChanged, this, [this] { schedule(); });
        connect(ws, &Workspace::aboutToRearrange, this, [this] { schedule(); });
        for (auto w : ws->windows())
            watch(w);
        auto bus = QDBusConnection::sessionBus();
        if (!bus.registerObject(ipc::path, this,
                                QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals)) {
            paused = true;
            qWarning() << "Strata D-Bus registration failed. Layouts suspended.";
        }
        for (int i = 0; i < int(modes.size()); ++i)
            shortcut(label(Mode(i)), QString("Meta+Alt+%1").arg(i + 1));
        shortcut("next", "Meta+Alt+Space");
        shortcut("right", "Meta+Alt+Right");
        shortcut("left", "Meta+Alt+Left");
        shortcut("recover", "Meta+Ctrl+Alt+F");
        for (QString s : {"scratch", "pin",          "unpin",   "up",     "down",   "swap-next", "swap-prev",
                          "grow",    "shrink",       "promote", "join",   "detach", "rotate",    "undo",
                          "redo",    "float-window", "suspend", "resume", "reset",  "previous"})
            shortcut(s);
        schedule();
    }
    ~Controller() override
    {
        QDBusConnection::sessionBus().unregisterObject(ipc::path);
        if (workspace() && !QCoreApplication::closingDown())
            releaseAll();
        config->syncNow();
    }
  Q_SIGNALS:
    void Changed();
  public Q_SLOTS:
    QString Command(QString a, QString screen)
    {
        auto *o = output(screen);
        if (a == "inspect")
            return inspect(o);
        if (a == "status")
            return report(o);
        if (a == "reload") {
            config->syncNow();
            read();
            if (remember) {
                for (auto *out : workspace()->outputs())
                    rememberMode(out, desk(out).state.mode);
            }
            schedule();
            return "ok";
        }
        if (a == "recover" || a == "suspend") {
            paused = true;
            releaseAll();
            if (a == "recover") {
                for (auto &[w, c] : windows)
                    c.excluded = false;
                for (auto &[k, d] : desks)
                    d = Desk{};
                KConfigGroup(config, "Layouts").deleteGroup();
                config->syncNow();
                paused = false;
            }
            schedule();
            return "ok";
        }
        if (a == "resume") {
            paused = false;
            schedule();
            return "ok";
        }
        if (!o)
            return "error: output unavailable";
        if (paused)
            return "error: suspended, use resume";
        if (a == "scratch")
            return toggleScratch(o);
        if (a == "unpin") {
            unpin();
            schedule();
            return "ok";
        }
        if (a == "pin") {
            auto *w = workspace()->activeWindow();
            if (!allowed(w) || !windows.contains(w) || !w->isMinimizable() || !freeToMove(w) ||
                w->output() != o)
                return "error: no eligible active window";
            unpin();
            auto &c = windows.at(w);
            release(c);
            scratch = w;
            scratchAbove = w->keepAbove();
            return toggleScratch(o);
        }
        auto &d = desk(o);
        auto &l = d.state;
        auto it = std::find(modes.begin(), modes.end(), a.toStdString());
        if (it != modes.end() || a == "next" || a == "previous") {
            d.save();
            l.mode = it != modes.end() ? Mode(it - modes.begin())
                                       : Mode((int(l.mode) + (a == "next" ? 1 : 5)) % 6);
        } else if (a == "reset") {
            d.save();
            auto m = l.mode;
            l = Layout{};
            l.mode = m;
        } else if (a == "undo" || a == "redo") {
            auto &from = a == "undo" ? d.past : d.future;
            auto &to = a == "undo" ? d.future : d.past;
            if (from.empty())
                return "error: empty history";
            to.push_back(l);
            l = from.back();
            from.pop_back();
        } else if (a == "float-window") {
            auto c = windows.find(workspace()->activeWindow());
            if (c == windows.end() || !c->second.w || c->first->output() != o || !allowed(c->first))
                return "error: no eligible active window";
            c->second.excluded = !c->second.excluded;
        } else if (l.mode == Floating)
            return "error: choose a tiled layout first";
        else if (a == "left" || a == "right" || a == "up" || a == "down") {
            auto id = l.adjacent((a == "left" || a == "up") ? -1 : 1, a == "left" || a == "right");
            Window *w = findWindow(id);
            if (!w || w->isDeleted() || !w->isOnCurrentDesktop() || !w->isOnCurrentActivity() ||
                w->output() != o)
                return "error: no target";
            l.focus = id;
            display(windows.at(w));
            workspace()->activateWindow(w);
        } else {
            auto candidate = l;
            if (!candidate.act(a.toStdString(), opts))
                return "error: unavailable action";
            d.save();
            l = std::move(candidate);
        }
        rememberMode(o, l.mode);
        schedule();
        return "ok";
    }
};
} // namespace
class StrataFactory final : public KWin::PluginFactory
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID PluginFactory_iid FILE "metadata.json")
    Q_INTERFACES(KWin::PluginFactory)
  public:
    std::unique_ptr<Plugin> create() const override
    {
        if (!workspace() || !QDBusConnection::sessionBus().isConnected())
            return {};
        return std::make_unique<Controller>();
    }
};
#include "plugin.moc"
