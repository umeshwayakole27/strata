#include <QApplication>
#include <QLabel>
int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QLabel window(argc > 1 ? argv[1] : "Strata test");
    window.setWindowTitle(window.text());
    window.resize(320, 210);
    window.show();
    return app.exec();
}
