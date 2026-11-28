#include <QFile>
#include <QTemporaryDir>
#include <QtTest>
#include <cstdio>
#include <xkbcommon/xkbcommon.h>
#include <xkbcommon/xkbcommon-compose.h>
#include <xkbcommon/xkbcommon-keysyms.h>
#include "backend.h"

class ComposeTests : public QObject {
 Q_OBJECT
private slots:
 void includeAndOverrides() {
  QTemporaryDir dir; QVERIFY(dir.isValid());
  QFile included(dir.filePath("included")); QVERIFY(included.open(QIODevice::WriteOnly));
  included.write("<Multi_key> <space> <m> : \"old\"\n<Multi_key> <m> <e> : \"emoji\"\n"); included.close();
  QFile root(dir.filePath("Compose")); QVERIFY(root.open(QIODevice::WriteOnly));
  root.write("include \"included\"\n# Identification\n<Multi_key> <space> <m> : \"new\\\"value\"\n"); root.close();
  Backend backend(nullptr, root.fileName()); QCOMPARE(backend.error(), QString());
  QVariantMap match; for (const auto &entry : backend.entries()) { auto row = entry.toMap(); if (row.value("keys") == "Multi_key space m") match = row; }
  QCOMPARE(backend.entries().size(), 2); QCOMPARE(match.value("value").toString(), QString("new\"value")); QCOMPARE(match.value("category").toString(), QString("Identification")); QCOMPARE(match.value("source").toString(), QString("Personal"));
 }
 void missingFileIsReported() {
  QTemporaryDir dir; Backend backend(nullptr, dir.filePath("missing")); QVERIFY(!backend.error().isEmpty()); QVERIFY(backend.entries().isEmpty());
 }
 void editAddAndDeletePersonalEntries() {
  QTemporaryDir dir; QVERIFY(dir.isValid());
  const QString path = dir.filePath("Compose");
  QFile file(path); QVERIFY(file.open(QIODevice::WriteOnly));
  file.write("include \"system-compose\"\n# Keep this note\n<Multi_key> <m> : \"old\"\n"); file.close();
  Backend backend(nullptr, path);

  QVERIFY(backend.saveEntry("Multi_key m", "Multi_key n", "new \"value\""));
  QCOMPARE(backend.actionError(), QString());
  QFile saved(path); QVERIFY(saved.open(QIODevice::ReadOnly));
  const QString afterEdit = QString::fromUtf8(saved.readAll());
  QVERIFY(afterEdit.contains("include \"system-compose\""));
  QVERIFY(afterEdit.contains("# Keep this note"));
  QVERIFY(afterEdit.contains("<Multi_key> <n> : \"new \\\"value\\\"\""));
  QVERIFY(!afterEdit.contains("<Multi_key> <m> :"));
  saved.close();

  QVERIFY(backend.saveEntry("", "Multi_key x", "added"));
  QCOMPARE(backend.entries().size(), 2);
  QVERIFY(backend.deleteEntry("Multi_key x"));
  QCOMPARE(backend.entries().size(), 1);
  QVERIFY(backend.deleteEntry("Multi_key n"));
  QCOMPARE(backend.entries().size(), 0);
 }

 void rejectsDuplicatePersonalKeys() {
  QTemporaryDir dir; QVERIFY(dir.isValid());
  const QString path = dir.filePath("Compose");
  QFile file(path); QVERIFY(file.open(QIODevice::WriteOnly));
  file.write("<Multi_key> <m> : \"one\"\n<Multi_key> <n> : \"two\"\n"); file.close();
  Backend backend(nullptr, path);
  QVERIFY(!backend.saveEntry("", "Multi_key m", "duplicate"));
  QVERIFY(!backend.actionError().isEmpty());
  QVERIFY(!backend.deleteEntry("Multi_key missing"));
  QVERIFY(!backend.actionError().isEmpty());
 }

 void writesLinesAcceptedByLibxkbcommon() {
  QTemporaryDir dir; QVERIFY(dir.isValid());
  const QString path = dir.filePath("Compose");
  Backend backend(nullptr, path);
  const QString expected = QStringLiteral("line one\nline two\t\"quoted\"");
  QVERIFY(backend.saveEntry("", "Multi_key apostrophe e", expected));
  QFile file(path); QVERIFY(file.open(QIODevice::ReadOnly));
  const QByteArray contents = file.readAll();
  QVERIFY(contents.contains("\\012"));
  QVERIFY(contents.contains("\\011"));

  const QByteArray encodedPath = QFile::encodeName(path);
  FILE *composeFile = std::fopen(encodedPath.constData(), "r"); QVERIFY(composeFile);
  xkb_context *context = xkb_context_new(XKB_CONTEXT_NO_FLAGS); QVERIFY(context);
  xkb_compose_table *table = xkb_compose_table_new_from_file(
      context, composeFile, "en_US.UTF-8", XKB_COMPOSE_FORMAT_TEXT_V1, XKB_COMPOSE_COMPILE_NO_FLAGS);
  std::fclose(composeFile);
  QVERIFY(table);
  xkb_compose_state *state = xkb_compose_state_new(table, XKB_COMPOSE_STATE_NO_FLAGS); QVERIFY(state);
  QCOMPARE(xkb_compose_state_feed(state, XKB_KEY_Multi_key), XKB_COMPOSE_FEED_ACCEPTED);
  QCOMPARE(xkb_compose_state_feed(state, XKB_KEY_apostrophe), XKB_COMPOSE_FEED_ACCEPTED);
  QCOMPARE(xkb_compose_state_feed(state, XKB_KEY_e), XKB_COMPOSE_FEED_ACCEPTED);
  QCOMPARE(xkb_compose_state_get_status(state), XKB_COMPOSE_COMPOSED);
  char output[64] = {};
  const int outputLength = xkb_compose_state_get_utf8(state, output, sizeof(output));
  QVERIFY(outputLength > 0);
  QCOMPARE(QString::fromUtf8(output, outputLength), expected);
  xkb_compose_state_unref(state);
  xkb_compose_table_unref(table);
  xkb_context_unref(context);
 }

 void preservesSymlinkAndInlineCommentsAndRejectsStaleEdits() {
  QTemporaryDir dir; QVERIFY(dir.isValid());
  const QString target = dir.filePath("compose-data");
  const QString link = dir.filePath("Compose");
  QFile file(target); QVERIFY(file.open(QIODevice::WriteOnly));
  file.write("# retain this comment\r\n<Multi_key> <m> : \"old\" # shortcut note\r\n"); file.close();
  QVERIFY(QFile::link(target, link));
  Backend backend(nullptr, link);
  QVERIFY(backend.saveEntry("Multi_key m", "Multi_key n", "updated"));
  QVERIFY(QFileInfo(link).isSymLink());
  QFile saved(target); QVERIFY(saved.open(QIODevice::ReadOnly));
  const QByteArray result = saved.readAll();
  QVERIFY(result.contains("# retain this comment\r\n"));
  QVERIFY(result.contains("<Multi_key> <n> : \"updated\" # shortcut note\r\n"));

  saved.close();
  QFile external(target); QVERIFY(external.open(QIODevice::WriteOnly | QIODevice::Truncate));
  QVERIFY(external.write("<Multi_key> <n> : \"external change\"\n") > 0);
  external.close();
  QVERIFY(!backend.saveEntry("Multi_key n", "Multi_key x", "stale edit"));
  QVERIFY(backend.actionError().contains("changed on disk"));
 }
};
QTEST_GUILESS_MAIN(ComposeTests)
#include "omaxcompose_tests.moc"
