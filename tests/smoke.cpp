#include <QApplication>
#include <QQuickView>
#include <QPluginLoader>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QTimer>
#include <QDir>
#include <QIcon>
#include <QFont>
#include <QJsonObject>
#include <QDebug>
int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QIcon::setThemeName("breeze");
    QFont f("DejaVu Sans");
    f.setPixelSize(13);
    app.setFont(f);
    QPluginLoader plugin(QCoreApplication::applicationDirPath() + "/strata.so");
    auto meta = plugin.metaData();
    if (!plugin.instance() || !meta["IID"].toString().startsWith("org.kde.kwin.PluginFactoryInterface6.8.") ||
        meta["MetaData"].toObject()["KPlugin"].toObject()["EnabledByDefault"].toBool(true)) {
        qCritical() << plugin.errorString() << meta;
        return 1;
    }
    qInfo() << "Factory loaded" << meta["IID"];
    for (auto name : {"libstrataclient.so", "kcm_strata.so"}) {
        QPluginLoader p(QCoreApplication::applicationDirPath() + "/" + name);
        if (!p.instance()) {
            qCritical() << p.errorString();
            return 2;
        }
        qInfo() << name << "loaded";
    }
    QQuickView view;
    QQmlComponent component(
        view.engine(), QUrl::fromLocalFile(QDir::current().absoluteFilePath("widget/contents/ui/main.qml")));
    if (!component.isReady()) {
        qCritical() << component.errors();
        return 3;
    }
    qInfo() << "Plasmoid component compiled";
    view.setSource(QUrl::fromLocalFile(QDir::current().absoluteFilePath("tests/preview.qml")));
    if (view.status() != QQuickView::Ready)
        return 4;
    view.show();
    QTimer::singleShot(650, &app, [&] {
        auto image = view.grabWindow();
        if (image.isNull()) {
            app.exit(5);
            return;
        }
        qInfo() << "Chooser rendered" << image.size();
        if (argc > 1 && !image.save(argv[1])) {
            app.exit(6);
            return;
        }
        app.exit(0);
    });
    return app.exec();
}
