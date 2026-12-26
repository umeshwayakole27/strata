#include "ipc.hpp"
#include <QQmlExtensionPlugin>
#include <QQmlEngine>
#include <QDBusServiceWatcher>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QJsonDocument>
#include <QProcess>
#include <QTimer>
class StrataClient : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap state READ state NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString screen READ screen WRITE setScreen NOTIFY screenChanged)
    QDBusServiceWatcher watcher;
    QTimer timer;
    QVariantMap data;
    QString message, target;
    quint64 generation = 0;

  public:
    explicit StrataClient(QObject *parent = nullptr)
        : QObject(parent), watcher("org.kde.KWin", QDBusConnection::sessionBus(),
                                   QDBusServiceWatcher::WatchForOwnerChange, this)
    {
        timer.setSingleShot(true);
        timer.setInterval(25);
        connect(&timer, &QTimer::timeout, this, &StrataClient::refresh);
        connect(&watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, &StrataClient::refresh);
        QDBusConnection::sessionBus().connect("org.kde.KWin", ipc::path, ipc::iface, "Changed", this,
                                              SLOT(refresh()));
        timer.start();
    }
    QVariantMap state() const
    {
        return data;
    }
    QString error() const
    {
        return message;
    }
    QString screen() const
    {
        return target;
    }
    void setScreen(QString s)
    {
        if (s != target) {
            target = s;
            Q_EMIT screenChanged();
            refresh();
        }
    }
    Q_INVOKABLE void configure()
    {
        QProcess::startDetached("kcmshell6", {"kcm_strata"});
    }
    Q_INVOKABLE void load()
    {
        auto *process = new QProcess(this);
        connect(process, &QProcess::finished, this, [this, process](int code, QProcess::ExitStatus status) {
            if (code != 0 || status != QProcess::NormalExit) {
                message = tr("Cannot load Strata. Run stratactl doctor in a terminal.");
                Q_EMIT changed();
            }
            process->deleteLater();
            timer.start();
        });
        connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart) {
                message = tr("stratactl not found");
                Q_EMIT changed();
                process->deleteLater();
            }
        });
        process->start("stratactl", {"load"});
    }
    Q_INVOKABLE void run(QString a)
    {
        auto req = QDBusConnection::sessionBus().asyncCall(ipc::request(a, target), 2000);
        auto w = new QDBusPendingCallWatcher(req, this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
            QDBusPendingReply<QString> r = *w;
            w->deleteLater();
            message = r.isError()                     ? tr("Strata is offline")
                      : r.value().startsWith("error") ? r.value()
                                                      : QString();
            Q_EMIT changed();
            timer.start();
        });
    }
  public Q_SLOTS:
    void refresh()
    {
        auto n = ++generation;
        auto w = new QDBusPendingCallWatcher(
            QDBusConnection::sessionBus().asyncCall(ipc::request("status", target), 2000), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, n] {
            QDBusPendingReply<QString> r = *w;
            w->deleteLater();
            if (n != generation)
                return;
            auto next =
                r.isError() ? QVariantMap{} : QJsonDocument::fromJson(r.value().toUtf8()).toVariant().toMap();
            if (next != data) {
                data = next;
                message.clear();
                Q_EMIT changed();
            }
        });
    }
  Q_SIGNALS:
    void changed();
    void screenChanged();
};
class ClientPlugin : public QQmlExtensionPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QQmlExtensionInterface_iid)
  public:
    void registerTypes(const char *uri) override
    {
        qmlRegisterType<StrataClient>(uri, 1, 0, "StrataClient");
    }
};
#include "client.moc"
