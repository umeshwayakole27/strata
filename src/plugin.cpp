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
#include <QRegularExpression>
#include <QJsonArray>
#include <optional>
#include <map>
#include <unordered_set>

using namespace KWin;
namespace
{
using namespace strata;
struct Desk {
    Layout state, view;
    Mode lastTiled = Dwindle;
    Mode beforeMonocle = Dwindle;
    std::optional<int> gapDelta;
    bool peekActive = false;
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
    std::optional<strata::Rect> drag;
    QString dragKey;
    bool resizing = false;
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
           !w->isInteractiveMove() && !w->isInteractiveResize() && !w->requestedTile();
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
    QList<QRegularExpression> exclusions;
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
            if (!scratch)
                return "error: window closed";
            if (scratch->output() != o)
                scratch->sendToOutput(o);
            c.parked = false;
            if (scratch)
                scratch->setMinimized(false);
            if (scratch)
                scratch->setKeepAbove(true);
            if (scratch)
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
        opts.peek = g.readEntry("Peek", false);
        opts.center = g.readEntry("Center", false);
        opts.wrap = g.readEntry("Wrap", true);
        remember = g.readEntry("Remember", false);
        exclusions.clear();
        for (auto s : g.readEntry("Exclude", QString("org.kde.kcalc,org.kde.systemsettings,steam"))
                          .split(',', Qt::SkipEmptyParts)) {
            if (!s.trimmed().isEmpty())
                exclusions.append(
                    QRegularExpression(QRegularExpression::wildcardToRegularExpression(s.trimmed()),
                                       QRegularExpression::CaseInsensitiveOption));
        }
        for (auto &[key, d] : desks)
            d.gapDelta.reset();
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
                if (d.state.mode != Floating)
                    d.lastTiled = d.state.mode;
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
        if (!w || (windows.contains(w) && windows.at(w).w))
            return;
        windows.insert_or_assign(w, Client{w, ++serial});
        auto queue = [this] { schedule(); };
        connect(w, &Window::desktopsChanged, this, queue);
        connect(w, &Window::activitiesChanged, this, queue);
        connect(w, &Window::fullScreenChanged, this, queue);
        connect(w, &Window::maximizedChanged, this, queue);
        connect(w, &Window::outputChanged, this, queue);
        connect(w, &Window::requestedTileChanged, this, [this, w] {
            if (auto it = windows.find(w); it != windows.end() && it->second.w && w->requestedTile()) {
                it->second.original.reset();
                display(it->second);
            }
            schedule();
        });
        connect(w, &Window::interactiveMoveResizeStarted, this, [this, w] {
            auto it = windows.find(w);
            if (it == windows.end() || !it->second.w || !w->output() || paused)
                return;
            auto &c = it->second;
            auto &d = desk(w->output());
            auto planned = std::ranges::find(d.state.last, c.id, &strata::Placement::id);
            if (planned == d.state.last.end() || !c.original || d.state.mode == Floating)
                return;
            c.drag = planned->rect;
            c.dragKey = keyFor(w->output());
            c.resizing = w->isInteractiveResize();
        });
        connect(w, &Window::interactiveMoveResizeFinished, this, [this, w] {
            auto it = windows.find(w);
            if (it == windows.end() || !it->second.w || !it->second.drag)
                return schedule();
            auto &c = it->second;
            auto before = *c.drag;
            c.drag.reset();
            if (!w->output() || paused || c.dragKey != keyFor(w->output()) || ignored(c) ||
                w->requestedTile())
                return schedule();
            auto &d = desk(w->output());
            auto candidate = d.state;
            auto r = w->frameGeometry();
            bool changed = false;
            if (c.resizing)
                changed =
                    candidate.resize(c.id, before, {int(r.x()), int(r.y()), int(r.width()), int(r.height())},
                                     effective(d, w->output()));
            else {
                const auto center = r.center();
                for (const auto &p : d.view.last)
                    if (p.id != c.id && QRectF(p.rect.x, p.rect.y, p.rect.w, p.rect.h).contains(center)) {
                        changed = candidate.swap(c.id, p.id);
                        break;
                    }
            }
            if (changed) {
                d.save();
                d.state = std::move(candidate);
            }
            schedule();
        });
        connect(w, &Window::minimizedChanged, this, [this, w] {
            if (auto it = windows.find(w); it != windows.end() && it->second.w && !w->isMinimized())
                it->second.parked = false;
            schedule();
        });
        connect(w, &QObject::destroyed, this, [this, w] {
            if (auto it = windows.find(w); it != windows.end())
                it->second.w.clear();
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
        return !allowed(w) || c.excluded || std::ranges::any_of(exclusions, [&](const auto &pattern) {
            return pattern.match(w->resourceClass()).hasMatch();
        });
    }
    Window *findWindow(Id id)
    {
        for (auto &[w, c] : windows)
            if (c.id == id)
                return c.w;
        return nullptr;
    }
    strata::Options effective(const Desk &d, LogicalOutput *o) const
    {
        auto result = opts;
        result.inner = std::clamp(opts.inner + d.gapDelta.value_or(0), 0, 64);
        result.outer = std::clamp(opts.outer + d.gapDelta.value_or(0), 0, 64);
        const QRectF area = workspace()->clientArea(MaximizeArea, o);
        const auto screen = o->geometry();
        result.peek = opts.peek && workspace()->outputs().size() == 1 &&
                      qFuzzyCompare(area.left(), double(screen.left())) &&
                      qFuzzyCompare(area.right(), double(screen.right()));
        return result;
    }
    void arrange(LogicalOutput *o)
    {
        auto &d = desk(o);
        auto &state = d.state;
        Ids all, visible;
        Id active = 0;
        std::map<Id, Client *> candidates;
        for (auto &[key, c] : windows) {
            auto *w = c.w.data();
            if (!w || w->isDeleted() || w->output() != o || w == scratch)
                continue;
            bool excluded = ignored(c);
            if (paused || excluded || state.mode == Floating) {
                if (paused || excluded || (w->isOnCurrentDesktop() && w->isOnCurrentActivity()))
                    release(c);
                w = c.w.data();
                if (!w || w->isDeleted() || excluded || paused)
                    continue;
            }
            if (!w->isOnCurrentDesktop() || !w->isOnCurrentActivity() || w->requestedTile())
                continue;
            all.push_back(c.id);
            if (!freeToMove(w) || (w->isHidden() && !c.parked) || (w->isMinimized() && !c.parked))
                continue;
            if (w == workspace()->activeWindow())
                active = c.id;
            candidates.emplace(c.id, &c);
            visible.push_back(c.id);
        }
        std::sort(all.begin(), all.end());
        std::sort(visible.begin(), visible.end());
        if (paused) {
            d.view = {};
            d.peekActive = false;
            state.last.clear();
            return;
        }
        state.sync(all, active);
        // A minimized, maximized, or dragged window is omitted only from the
        // projection; its persistent position and ratios survive the change.
        Layout view = state;
        view.sync(visible, active);
        const QRectF area = workspace()->clientArea(MaximizeArea, o);
        auto options = effective(d, o);
        d.peekActive = options.peek && state.mode == Scrolling;
        auto placements = view.arrange({int(std::ceil(area.x())), int(std::ceil(area.y())),
                                        int(std::floor(area.right()) - std::ceil(area.x())),
                                        int(std::floor(area.bottom()) - std::ceil(area.y()))},
                                       options);
        if (view.focus)
            state.focus = view.focus;
        state.scrollOffset = view.scrollOffset;
        if (view.mode == Scrolling && view.first < view.columns.size()) {
            const auto id = view.columns[view.first].ids.front();
            for (size_t i = 0; i < state.columns.size(); ++i)
                if (std::ranges::find(state.columns[i].ids, id) != state.columns[i].ids.end()) {
                    state.first = i;
                    break;
                }
        }
        state.last = view.last;
        d.view = std::move(view);
        if (state.mode == Floating || area.isEmpty() || placements.empty())
            return;
        std::unordered_set<Id> shown;
        for (auto &p : placements) {
            shown.insert(p.id);
            auto &c = *candidates.at(p.id);
            auto *w = c.w.data();
            if (!w || w->isDeleted())
                continue;
            display(c);
            w = c.w.data();
            if (!w || w->isDeleted() || !freeToMove(w))
                continue;
            auto r = p.rect;
            if (r.w < std::max(64.0, w->minSize().width()) || r.h < std::max(48.0, w->minSize().height())) {
                release(c);
                continue;
            }
            if (!c.original)
                c.original = w->frameGeometry();
            RectF target(r.x, r.y, r.w, r.h);
            if (w->moveResizeGeometry() != target)
                w->moveResize(target);
        }
        // Never minimize clients that could not be placed in a non-overflow layout.
        if (state.mode != Scrolling && state.mode != Monocle) {
            for (auto &[id, c] : candidates)
                display(*c);
            return;
        }
        for (auto &[id, c] : candidates) {
            if (!c->w || c->w->isDeleted() || c->parked || !c->w->isMinimizable() || !freeToMove(c->w))
                continue;
            if (!shown.contains(id)) {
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
        obj["version"] = "0.2.0";
        obj["kwin"] = QString(KWIN_VERSION_STRING);
        obj["paused"] = paused;
        obj["inner"] = opts.inner;
        obj["outer"] = opts.outer;
        if (o) {
            auto &d = desk(o);
            auto &l = d.view;
            auto options = effective(d, o);
            obj["inner"] = options.inner;
            obj["outer"] = options.outer;
            obj["peek"] = d.peekActive;
            obj["canUndo"] = !d.past.empty();
            obj["canRedo"] = !d.future.empty();
            obj["column"] = l.columns.empty() ? 0 : int(l.col() + 1);
            QJsonArray columns;
            for (const auto &c : l.columns) {
                const bool visible = std::ranges::any_of(
                    l.last, [&](const auto &p) { return std::ranges::find(c.ids, p.id) != c.ids.end(); });
                columns.append(QJsonObject{{"width", c.width ? c.width : opts.column},
                                           {"count", int(c.ids.size())},
                                           {"visible", visible}});
            }
            obj["columnInfo"] = columns;
            obj["output"] = o->name();
            obj["desktop"] = keyFor(o).section('@', 0, 0);
            obj["mode"] = label(d.state.mode);
            obj["count"] = paused || l.mode == Floating ? 0 : int(l.order.size());
            obj["scratchpad"] = !scratch.isNull();
            obj["focus"] = double(l.focus);
            obj["columns"] = int(l.columns.size());
        }
        QJsonArray list;
        for (auto *display : workspace()->outputs()) {
            QJsonObject item;
            item["name"] = display->name();
            const auto &d = desk(display);
            const auto &state = d.state;
            item["mode"] = label(state.mode);
            item["count"] = paused || state.mode == Floating ? 0 : int(d.view.order.size());
            item["focus"] = double(d.view.focus);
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
        std::erase_if(windows, [](const auto &entry) { return entry.second.w.isNull(); });
        for (auto *o : workspace()->outputs())
            arrange(o);
        QString state;
        for (auto *o : workspace()->outputs())
            state += report(o);
        if (auto *o = output({}))
            state += o->name();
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
            if (auto it = windows.find(w); it != windows.end())
                it->second.w.clear();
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
        shortcut("up", "Meta+Alt+Up");
        shortcut("down", "Meta+Alt+Down");
        shortcut("toggle-floating", "Meta+Alt+F");
        shortcut("recover", "Meta+Ctrl+Alt+F");
        for (QString s : {"scratch",        "pin",          "unpin",
                          "swap-next",      "swap-prev",    "grow",
                          "shrink",         "promote",      "join",
                          "detach",         "rotate",       "undo",
                          "redo",           "float-window", "suspend",
                          "resume",         "reset",        "previous",
                          "toggle-monocle", "next-window",  "previous-window",
                          "swap-left",      "swap-right",   "swap-up",
                          "swap-down",      "column-left",  "column-right",
                          "width-next",     "width-prev",   "gap-increase",
                          "gap-decrease",   "gap-reset"})
            shortcut(s);
        schedule();
    }
    ~Controller() override
    {
        auto bus = QDBusConnection::sessionBus();
        bus.unregisterObject(ipc::path);
        bus.send(QDBusMessage::createSignal(ipc::path, ipc::iface, "Changed"));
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
            if (!c.w || c.w->isDeleted())
                return "error: window closed";
            scratch = c.w;
            scratchAbove = scratch->keepAbove();
            return toggleScratch(o);
        }
        if (refresh.isActive()) {
            refresh.stop();
            refreshNow();
        }
        auto &d = desk(o);
        auto &l = d.state;
        auto it = std::find(modes.begin(), modes.end(), a.toStdString());
        if (it != modes.end() || a == "next" || a == "previous" || a == "toggle-floating" ||
            a == "toggle-monocle") {
            Mode next = l.mode;
            if (it != modes.end())
                next = Mode(it - modes.begin());
            else if (a == "toggle-floating")
                next = l.mode == Floating ? d.lastTiled : Floating;
            else if (a == "toggle-monocle")
                next = l.mode == Monocle ? d.beforeMonocle : Monocle;
            else
                next = Mode((int(l.mode) + (a == "next" ? 1 : int(modes.size()) - 1)) % modes.size());
            if (next != l.mode) {
                d.save();
                if (next == Monocle)
                    d.beforeMonocle = l.mode;
                l.mode = next;
            }
        } else if (a == "gap-increase" || a == "gap-decrease" || a == "gap-reset") {
            if (a == "gap-reset")
                d.gapDelta.reset();
            else
                d.gapDelta = std::clamp(d.gapDelta.value_or(0) + (a == "gap-increase" ? 2 : -2), -64, 64);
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
            if (c == windows.end() || !c->second.w || c->second.w->output() != o || !allowed(c->second.w))
                return "error: no eligible active window";
            c->second.excluded = !c->second.excluded;
        } else if (l.mode == Floating)
            return "error: choose a tiled layout first";
        else if (a == "left" || a == "right" || a == "up" || a == "down" ||
                 (a.startsWith("swap-") && a != "swap-next" && a != "swap-prev") || a == "next-window" ||
                 a == "previous-window") {
            auto &view = d.view;
            const bool swapping = a.startsWith("swap-");
            const auto direction = swapping ? a.mid(5) : a;
            Id id = 0;
            if (direction == "next-window" || direction == "previous-window") {
                const int count = int(view.order.size());
                if (count) {
                    int index = int(std::ranges::find(view.order, view.focus) - view.order.begin());
                    int next = index + (direction == "next-window" ? 1 : -1);
                    if (opts.wrap || (next >= 0 && next < count))
                        id = view.order[(next + count) % count];
                }
            } else if (direction == "left" || direction == "right" || direction == "up" ||
                       direction == "down") {
                id = view.directional(direction == "left"    ? Direction::Left
                                      : direction == "right" ? Direction::Right
                                      : direction == "up"    ? Direction::Up
                                                             : Direction::Down,
                                      opts.wrap);
            }
            QPointer<Window> w = findWindow(id);
            if (!w || id == view.focus || w->isDeleted() || !w->isOnCurrentDesktop() ||
                !w->isOnCurrentActivity() || w->output() != o)
                return "error: no target";
            if (swapping) {
                d.save();
                l.swap(view.focus, id);
            } else {
                l.focus = id;
                view.focus = id;
                display(windows.at(w.data()));
                if (w)
                    workspace()->activateWindow(w);
            }
        } else {
            auto candidate = l;
            if (!d.view.focus || !candidate.act(a.toStdString(), effective(d, o)))
                return "error: unavailable action";
            d.save();
            l = std::move(candidate);
        }
        if (l.mode != Floating)
            d.lastTiled = l.mode;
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
