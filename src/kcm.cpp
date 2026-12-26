#include "ipc.hpp"
#include <KCModule>
#include <KPluginFactory>
#include <KConfig>
#include <KConfigGroup>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>
#include <QCheckBox>
#include <QPushButton>
#include <QProcess>
#include <QDBusPendingCall>
class Settings final : public KCModule
{
    Q_OBJECT
    QSpinBox *inner, *outer, *column, *ratio;
    QCheckBox *smart, *remember, *peek, *center, *wrap;
    QLineEdit *exclude;
    QLabel *msg;
    void populate(bool reset)
    {
        KConfig config("stratarc", KConfig::SimpleConfig);
        KConfigGroup g(&config, "General");
        inner->setValue(reset ? 8 : g.readEntry("Inner", 8));
        outer->setValue(reset ? 8 : g.readEntry("Outer", 8));
        column->setValue(reset ? 47 : g.readEntry("Column", 47));
        ratio->setValue(reset ? 55 : g.readEntry("Master", 55));
        smart->setChecked(reset || g.readEntry("Smart", true));
        remember->setChecked(!reset && g.readEntry("Remember", false));
        peek->setChecked(!reset && g.readEntry("Peek", false));
        center->setChecked(!reset && g.readEntry("Center", false));
        wrap->setChecked(reset || g.readEntry("Wrap", true));
        QString ids = "org.kde.kcalc,org.kde.systemsettings,steam";
        exclude->setText(reset ? ids : g.readEntry("Exclude", ids));
        setNeedsSave(reset);
    }

  public:
    Settings(QObject *parent, const KPluginMetaData &data) : KCModule(qobject_cast<QWidget *>(parent), data)
    {
        auto form = new QFormLayout(widget());
        auto heading = [&](QString s) {
            auto label = new QLabel(s);
            auto f = label->font();
            f.setBold(true);
            label->setFont(f);
            form->addRow(label);
        };
        auto field = [&](QString name, int low, int high, QString unit) {
            auto box = new QSpinBox;
            box->setRange(low, high);
            box->setSuffix(unit);
            form->addRow(name, box);
            connect(box, &QSpinBox::valueChanged, this, [this] { markAsChanged(); });
            return box;
        };
        auto option = [&](QString name) {
            auto box = new QCheckBox(name);
            form->addRow(box);
            connect(box, &QCheckBox::toggled, this, [this] { markAsChanged(); });
            return box;
        };
        heading(tr("Window spacing"));
        inner = field(tr("Between windows"), 0, 64, tr(" px"));
        outer = field(tr("At screen edges"), 0, 64, tr(" px"));
        smart = option(tr("Remove margins for a single window"));
        heading(tr("Layout defaults"));
        column = field(tr("Scrolling column width"), 20, 100, "%");
        ratio = field(tr("Master width"), 20, 80, "%");
        remember = option(tr("Remember layout per desktop and display after login"));
        heading(tr("Scrolling and navigation"));
        peek = option(tr("Experimental: allow partially visible columns"));
        auto warning = new QLabel(tr("Only on one display with a full-width work area. Actual compositor "
                                     "clipping and input are not verified. Off is the safe default."));
        warning->setWordWrap(true);
        form->addRow(warning);
        center = option(tr("Center focused column when partial columns are enabled"));
        wrap = option(tr("Wrap at ends of column and sequential navigation"));
        heading(tr("Window rules"));
        exclude = new QLineEdit;
        form->addRow(tr("Always float"), exclude);
        connect(exclude, &QLineEdit::textEdited, this, [this] { markAsChanged(); });
        auto tip = new QLabel(tr(
            "Separate application IDs or wildcard patterns (* and ?) with commas. Dialogs and pinned windows "
            "stay outside automatic tiling."));
        tip->setWordWrap(true);
        form->addRow(tip);
        heading(tr("Shortcuts"));
        auto button = new QPushButton(tr("Configure KDE shortcuts…"));
        form->addRow(button);
        connect(button, &QPushButton::clicked, this,
                [] { QProcess::startDetached("kcmshell6", {"kcm_keys"}); });
        form->addRow(new QLabel(tr("Search for Strata in the KWin shortcuts.")));
        msg = new QLabel;
        form->addRow(msg);
        load();
    }
    void load() override
    {
        populate(false);
    }
    void defaults() override
    {
        populate(true);
    }
    void save() override
    {
        KConfig config("stratarc", KConfig::SimpleConfig);
        KConfigGroup g(&config, "General");
        g.writeEntry("Inner", inner->value());
        g.writeEntry("Outer", outer->value());
        g.writeEntry("Column", column->value());
        g.writeEntry("Master", ratio->value());
        g.writeEntry("Smart", smart->isChecked());
        g.writeEntry("Remember", remember->isChecked());
        g.writeEntry("Peek", peek->isChecked());
        g.writeEntry("Center", center->isChecked());
        g.writeEntry("Wrap", wrap->isChecked());
        g.writeEntry("Exclude", exclude->text());
        if (!config.syncNow()) {
            msg->setText(tr("Unable to save stratarc"));
            return;
        }
        setNeedsSave(false);
        msg->clear();
        QDBusConnection::sessionBus().asyncCall(ipc::request("reload"));
    }
};
K_PLUGIN_CLASS_WITH_JSON(Settings, "kcm_strata.json")
#include "kcm.moc"
