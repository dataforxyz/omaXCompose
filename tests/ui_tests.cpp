#include <QFile>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>
#include <memory>
#include <unistd.h>
#include "backend.h"
#include "keycapture.h"
#include "theme.h"
#include "translator.h"

static const QByteArray initialFile =
    "# keep this note\n<Multi_key> <space> <n> : \"name\"\n<Multi_key> <t> <t> : \"phrase\"\n";
static const QString longOutput = QStringLiteral(
    "What's Community\nexample.com/one\n\nMonthly Events\nexample.com/two\nexample.com/three\n\n"
    "Live\nexample.com/four\n\nProfile\nexample.com/five\n");

// Drives the real window against a temporary Compose file and a fake omarchy command.
struct App {
 QTemporaryDir dir;
 QString path;
 std::unique_ptr<Backend> backend;
 Theme theme{dir.path()}; KeyCapture keyCapture; Translator translator;
 std::unique_ptr<QQmlApplicationEngine> engine;
 QQuickWindow *window = nullptr;
 QQuickItem *output = nullptr;

 ~App() { QFile::setPermissions(dir.path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner); }

 bool start(const QByteArray &contents, bool autoSave) {
  path = dir.filePath("Compose");
  QFile file(path); if (!file.open(QIODevice::WriteOnly)) return false;
  file.write(contents); file.close();
  const QString helper = dir.filePath("omarchy");
  QFile script(helper); if (!script.open(QIODevice::WriteOnly)) return false;
  script.write("#!/bin/sh\nexit 0\n"); script.close();
  script.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
  { QSettings settings; settings.clear(); settings.setValue("autoSave", autoSave); }
  backend = std::make_unique<Backend>(nullptr, path, helper);
  engine = std::make_unique<QQmlApplicationEngine>();
  engine->rootContext()->setContextProperty("translator", &translator);
  engine->rootContext()->setContextProperty("theme", &theme);
  engine->rootContext()->setContextProperty("backend", backend.get());
  engine->rootContext()->setContextProperty("keyCapture", &keyCapture);
  engine->load(QUrl("qrc:/Main.qml"));
  if (engine->rootObjects().isEmpty()) return false;
  window = qobject_cast<QQuickWindow *>(engine->rootObjects().first());
  output = window->findChild<QQuickItem *>("shortcutOutput");
  window->requestActivate();
  return output && QTest::qWaitForWindowActive(window);
 }
 QByteArray disk() const { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }

 // New shortcut, recorded as Compose, i, a, with the given output.
 bool draft(const QString &text) {
  QTest::keyClick(window, Qt::Key_N, Qt::ControlModifier);
  if (!QTest::qWaitFor([&] { return window->property("creating").toBool(); })) return false;
  if (!QTest::qWaitFor([&] {
       if (!keyCapture.active()) QTest::keyClick(window, Qt::Key_Space);
       return keyCapture.active();
      })) return false;
  QTest::keyClick(window, Qt::Key_I); QTest::keyClick(window, Qt::Key_A);
  output->forceActiveFocus();
  output->setProperty("text", text);
  return window->property("sequenceText").toString() == "Multi_key i a";
 }
 void save() { QTest::keyClick(window, Qt::Key_S, Qt::ControlModifier); }
};

static QQuickItem *findText(QQuickItem *item, const QString &text) {
 if (item->isVisible() && item->property("text").toString() == text) return item;
 for (auto *child : item->childItems())
  if (auto *found = findText(child, text)) return found;
 return nullptr;
}

class UiTests : public QObject {
 Q_OBJECT
private slots:
 void savedShortcutKeepsItsKeysVisible() {
  App app; QVERIFY(app.start(initialFile, false));
  QVERIFY(app.draft(longOutput));
  app.save();
  QVERIFY(app.disk().contains("<Multi_key> <i> <a> : \"What's Community\\012example.com/one"));
  QVERIFY(app.disk().startsWith(initialFile));

  const QString keys = QStringLiteral("Compose  →  i  →  a");
  QTRY_VERIFY(findText(app.window->contentItem(), keys));
  QTest::qWait(100); // Let the layout settle.
  if (qEnvironmentVariableIsSet("SHOT")) app.window->grabWindow().save(qEnvironmentVariable("SHOT")); // Optional screenshot.
  auto *label = findText(app.window->contentItem(), keys);
  QQuickItem *row = label;
  while (row && !row->property("highlighted").isValid()) row = row->parentItem();
  QVERIFY(row);
  const QRectF bounds = label->mapRectToItem(row, label->boundingRect());
  QVERIFY2(QRectF(0, 0, row->width(), row->height()).contains(bounds),
           qPrintable(QString("keys at y=%1, height=%2 in a %3px row").arg(bounds.y()).arg(bounds.height()).arg(row->height())));
 }

 void autosaveSurvivesSwitchingWindows() {
  App app; QVERIFY(app.start(initialFile, true));
  QVERIFY(app.draft(longOutput));
  QWindow other; other.show(); other.requestActivate();
  QVERIFY(QTest::qWaitForWindowActive(&other));
  QVERIFY(!app.window->isActive());
  QTRY_VERIFY_WITH_TIMEOUT(app.disk().contains("<Multi_key> <i> <a>"), 4000);
 }

 void failedSaveShowsErrorAndKeepsDraft_data() {
  QTest::addColumn<bool>("autoSave");
  QTest::newRow("manual") << false;
  QTest::newRow("autosave") << true;
 }
 void failedSaveShowsErrorAndKeepsDraft() {
  if (geteuid() == 0) QSKIP("Root ignores directory permissions.");
  QFETCH(bool, autoSave);
  App app; QVERIFY(app.start(initialFile, autoSave));
  QVERIFY(QFile::setPermissions(app.dir.path(), QFileDevice::ReadOwner | QFileDevice::ExeOwner));
  QVERIFY(app.draft(longOutput));
  QTest::ignoreMessage(QtWarningMsg, QRegularExpression("^Shortcut not saved to .*/Compose: .*permissions"));
  if (!autoSave) app.save();
  QTRY_VERIFY_WITH_TIMEOUT(!app.window->property("formError").toString().isEmpty(), 4000);
  QVERIFY(findText(app.window->contentItem(), app.window->property("formError").toString()));
  QVERIFY(app.window->property("editing").toBool());
  QCOMPARE(app.output->property("text").toString(), longOutput);
  QCOMPARE(app.disk(), initialFile);
 }
};

int main(int argc, char **argv) {
 QTemporaryDir config;
 qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
 QGuiApplication app(argc, argv);
 app.setOrganizationName("OmaXComposeTests"); app.setApplicationName("OmaXComposeTests");
 app.setQuitOnLastWindowClosed(false);
 QQuickStyle::setStyle("Material");
 UiTests tests;
 return QTest::qExec(&tests, argc, argv);
}
#include "ui_tests.moc"
