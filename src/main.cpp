#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include "backend.h"
#include "keycapture.h"
#include "theme.h"
#include "translator.h"
int main(int argc, char *argv[]) {
 QGuiApplication app(argc, argv);
 app.setOrganizationName("OmaXCompose");
 app.setApplicationName("OmaXCompose"); app.setApplicationVersion("0.3.2");
 app.setDesktopFileName("omaxcompose"); app.setWindowIcon(QIcon::fromTheme("omaxcompose"));
 QQuickStyle::setStyle("Material");
 Translator translator; app.installTranslator(&translator); Theme theme; Backend backend; KeyCapture keyCapture;
 QQmlApplicationEngine engine; QObject::connect(&translator,&Translator::changed,&engine,&QQmlEngine::retranslate);
 engine.rootContext()->setContextProperty("translator",&translator);
 engine.rootContext()->setContextProperty("theme",&theme);
 engine.rootContext()->setContextProperty("backend",&backend);
 engine.rootContext()->setContextProperty("keyCapture",&keyCapture);
 engine.load(QUrl("qrc:/Main.qml")); if (engine.rootObjects().isEmpty()) return 1;
 return app.exec();
}
