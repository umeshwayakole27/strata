#include <QApplication>
#include <QLabel>
#include <QTimer>
#include <QFile>
#include <QTextStream>
int main(int argc,char**argv){
 QApplication app(argc,argv);
 QLabel window(argc>1?argv[1]:"Strata test");
 window.setWindowTitle(window.text());window.resize(320,210);window.show();
 QTimer t;
 QObject::connect(&t,&QTimer::timeout,&window,[&]{
 auto r=window.frameGeometry();
 QTextStream(stdout)<<r.x()<<" "<<r.y()<<" "<<r.width()<<" "<<r.height()<<" "<<window.isMinimized()<<Qt::endl;
 });
 t.start(100);
 return app.exec();
}
