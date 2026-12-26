#include "ipc.hpp"
#include <KConfig>
#include <KConfigGroup>
#include <QCoreApplication>
#include <QDBusReply>
#include <QDBusVariant>
#include <QTextStream>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    auto args = app.arguments().mid(1);
    QTextStream out(stdout), err(stderr);
    if (args.isEmpty() || args[0] == "--help") {
        out << R"(stratactl [--output DP-1] ACTION
  enable        Load now and at subsequent logins
  load          Load for this session only
  disable       Restore windows, unload and turn off autoload
  disable-offline  Turn off autoload without contacting KWin
  status | inspect | doctor | reload | recover | suspend | resume
  layout floating|dwindle|scrolling|master|grid|monocle|columns|rows|centered|next|previous
  float-window | left | right | up | down | join | detach | promote
  swap-prev | swap-next | grow | shrink | rotate | undo | redo | reset
  toggle-floating | toggle-monocle | next-window | previous-window
  swap-left | swap-right | swap-up | swap-down
  column-left | column-right | width-next | width-prev
  gap-increase | gap-decrease | gap-reset
  pin | scratch | unpin | settings
)";
        return 0;
    }
    QString output;
    if (args.first() == "--output" && args.size() >= 3) {
        output = args[1];
        args = args.mid(2);
    }
    if (!args.isEmpty() && args.first() == "layout" && args.size() > 1)
        args.removeFirst();
    args.removeAll("--json");
    if (args.size() != 1)
        return 2;
    QString cmd = args[0];
    if (cmd == "settings")
        return QProcess::execute("kcmshell6", {"kcm_strata"});
    auto startup = [&](bool on) {
        KConfig config("kwinrc", KConfig::SimpleConfig);
        KConfigGroup(&config, "Plugins").writeEntry("strataEnabled", on);
        return config.syncNow();
    };
    if (cmd == "disable-offline")
        return startup(false) ? 0 : 1;
    auto bus = QDBusConnection::sessionBus();
    auto plugin = [&](const QString &method) {
        auto msg = QDBusMessage::createMethodCall("org.kde.KWin", "/Plugins", "org.kde.KWin.Plugins", method);
        msg << QString("strata");
        return bus.call(msg, QDBus::Block, 5000);
    };
    auto call = [&](const QString &a) -> QDBusReply<QString> {
        return bus.call(ipc::request(a, output), QDBus::Block, 3500);
    };
    if (cmd == "enable" || cmd == "load") {
        if (!call("status").isValid()) {
            QDBusReply<bool> loaded = plugin("LoadPlugin");
            if (!loaded.isValid() || !loaded.value() || !call("status").isValid()) {
                err << "Cannot load Strata. " << loaded.error().message()
                    << " Check the KWin version and journal.\n";
                return 1;
            }
        }
        if (cmd == "enable" && !startup(true)) {
            err << "Loaded but failed to save autoload preference.\n";
            return 1;
        }
        cmd = "status";
    }
    if (cmd == "disable") {
        if (!startup(false))
            return 1;
        if (call("status").isValid()) {
            auto suspended = call("suspend");
            if (!suspended.isValid() || suspended.value() != "ok")
                return 1;
            auto r = plugin("UnloadPlugin");
            if (r.type() == QDBusMessage::ErrorMessage || call("status").isValid()) {
                err << "Autoload off. Could not confirm unload.\n";
                return 1;
            }
        } else {
            // The control endpoint may be broken even if the compositor is live.
            auto listed = QDBusMessage::createMethodCall("org.kde.KWin", "/Plugins",
                                                         "org.freedesktop.DBus.Properties", "Get");
            listed << QString("org.kde.KWin.Plugins") << QString("LoadedPlugins");
            QDBusReply<QDBusVariant> active = bus.call(listed, QDBus::Block, 2000);
            if (!active.isValid() || active.value().variant().toStringList().contains("strata")) {
                err << "Autoload off. Could not verify plugin unloaded; log out before uninstalling.\n";
                return 1;
            }
        }
        out << "Autoload off.\n";
        return 0;
    }
    if (cmd == "doctor") {
        out << "Strata 0.2.0 · compiled for KWin " STRATA_KWIN_VERSION "\nSession bus connected "
            << bus.isConnected() << "\n";
        QProcess::execute("kwin_wayland", {"--version"});
        cmd = "status";
    }
    auto r = call(cmd);
    if (!r.isValid()) {
        err << "Strata unavailable. " << r.error().message() << "\n";
        return 1;
    }
    out << r.value() << "\n";
    return r.value().startsWith("error") ? 1 : 0;
}
