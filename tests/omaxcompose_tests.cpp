#include <QFile>
#include <QScopeGuard>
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
 void appliesComposeChangesThroughOmarchyCommand() {
  QTemporaryDir dir; QVERIFY(dir.isValid());
  const QString helper = dir.filePath("omarchy");
  QFile script(helper); QVERIFY(script.open(QIODevice::WriteOnly));
  script.write("#!/bin/sh\n[ \"$1\" = restart ] && [ \"$2\" = xcompose ] || exit 2\nexit 0\n");
  script.close();
  QVERIFY(script.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner
                               | QFileDevice::ExeOwner));

  Backend backend(nullptr, dir.filePath("Compose"), helper);
  QVERIFY(backend.canApply());
  QSignalSpy finished(&backend, &Backend::applyFinished);
  QVERIFY(finished.isValid());
  QVERIFY(backend.applyChanges());
  QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 3000);
  QCOMPARE(finished.takeFirst().at(0).toBool(), true);
  QVERIFY(!backend.applying());
  QCOMPARE(backend.applyError(), QString());

  QFile failureScript(helper);
  QVERIFY(failureScript.open(QIODevice::WriteOnly | QIODevice::Truncate));
  failureScript.write("#!/bin/sh\nexit 7\n");
  failureScript.close();
  QVERIFY(backend.applyChanges());
  QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 3000);
  QCOMPARE(finished.takeFirst().at(0).toBool(), false);
  QVERIFY(!backend.applying());
  QVERIFY(backend.applyError().contains("exit code 7"));

  Backend unavailable(nullptr, dir.filePath("Compose"), dir.filePath("missing"));
  QVERIFY(!unavailable.canApply());
  QVERIFY(!unavailable.applyChanges());
  QVERIFY(unavailable.applyError().contains("Could not find"));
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

 void rejectsUnusableLengthsAndPrefixConflicts() {
  QTemporaryDir dir; QVERIFY(dir.isValid());
  QFile included(dir.filePath("included"));
  QVERIFY(included.open(QIODevice::WriteOnly));
  included.write("<Multi_key> <space> <m> : \"inherited\"\n"
                 "<Multi_key> <quoteright> <q> : eacute\n"
                 "<Multi_key> <x> : \"included x\"\n");
  included.close();
  QFile compose(dir.filePath("Compose"));
  QVERIFY(compose.open(QIODevice::WriteOnly));
  compose.write("include \"included\"\n<Multi_key> <x> : \"personal x\"\n");
  compose.close();
  Backend backend(nullptr, compose.fileName());
  QVERIFY(!backend.saveEntry("", "Multi_key space", "too short"));
  QVERIFY(backend.actionError().contains("overlaps"));
  QVERIFY(!backend.saveEntry("", "Multi_key space m z", "too long for prefix"));
  QVERIFY(backend.actionError().contains("overlaps"));
  QVERIFY(!backend.saveEntry("", "Multi_key apostrophe", "keysym alias"));
  QVERIFY(backend.actionError().contains("overlaps"));
  QVERIFY(!backend.saveEntry("Multi_key x", "Multi_key x y", "shadows an inherited rule"));
  QVERIFY(backend.actionError().contains("overlaps"));
  QVERIFY(!backend.saveEntry("", "Multi_key a b c d e f g h i j", "too many keys"));
  QVERIFY(backend.actionError().contains("at most 10"));
  QVERIFY(backend.saveEntry("", "Multi_key a b c d e f g h i", "10 keys"));
 }

 void reportsLiveSequenceConflictsBeforeSave() {
  QTemporaryDir dir; QVERIFY(dir.isValid());
  QFile included(dir.filePath("included"));
  QVERIFY(included.open(QIODevice::WriteOnly));
  included.write("<Multi_key> <space> <m> : \"inherited\"\n"
                 "<Multi_key> <quoteright> <q> : eacute\n"
                 "<Multi_key> <x> : \"inherited x\"\n");
  included.close();
  QFile compose(dir.filePath("Compose"));
  QVERIFY(compose.open(QIODevice::WriteOnly));
  compose.write("include \"included\"\n"
                "<Multi_key> <x> : \"personal x\"\n"
                "<Multi_key> <n> : \"personal n\"\n");
  compose.close();
  Backend backend(nullptr, compose.fileName());

  QVariantMap overlap = backend.sequenceConflict({}, "Multi_key space");
  QCOMPARE(overlap.value("kind").toString(), QStringLiteral("overlap"));
  QCOMPARE(overlap.value("keys").toString(), QStringLiteral("Multi_key space m"));

  QVariantMap alias = backend.sequenceConflict({}, "Multi_key apostrophe");
  QCOMPARE(alias.value("kind").toString(), QStringLiteral("overlap"));
  QCOMPARE(alias.value("keys").toString(), QStringLiteral("Multi_key quoteright q"));

  QVariantMap duplicate = backend.sequenceConflict({}, "Multi_key n");
  QCOMPARE(duplicate.value("kind").toString(), QStringLiteral("duplicate"));
  QCOMPARE(duplicate.value("keys").toString(), QStringLiteral("Multi_key n"));

  QVariantMap inheritedOverride = backend.sequenceConflict("Multi_key x", "Multi_key x");
  QCOMPARE(inheritedOverride.value("kind").toString(), QStringLiteral("override"));
  QCOMPARE(inheritedOverride.value("keys").toString(), QStringLiteral("Multi_key x"));

  QVariantMap exposedInherited = backend.sequenceConflict("Multi_key x", "Multi_key x y");
  QCOMPARE(exposedInherited.value("kind").toString(), QStringLiteral("overlap"));
  QCOMPARE(exposedInherited.value("keys").toString(), QStringLiteral("Multi_key x"));
 }

 void ignoresMalformedResultsAndRefreshesConflictCacheOnSave() {
  QTemporaryDir dir; QVERIFY(dir.isValid());
  QFile file(dir.filePath("Compose"));
  QVERIFY(file.open(QIODevice::WriteOnly));
  file.write("<Multi_key> <x> <y> : garbage\n"
             "garbage <Multi_key> <x> <y> : \"invalid prefix\"\n"
             "<Multi_key> <x> <a> <b> <c> <d> <e> <f> <g> <h> <i> : \"too many keys\"\n");
  file.close();
  Backend backend(nullptr, file.fileName());
  QVERIFY(backend.sequenceConflict("", "Multi_key x").isEmpty());
  QVERIFY(backend.saveEntry("", "Multi_key x", "works"));

  QVERIFY(file.open(QIODevice::Append));
  file.write("<Multi_key> <z> <a> : \"added outside the app\"\n");
  file.close();
  QVERIFY(backend.sequenceConflict("", "Multi_key z").isEmpty());
  QVERIFY(!backend.saveEntry("", "Multi_key z", "would conflict"));
  QCOMPARE(backend.sequenceConflict("", "Multi_key z").value("kind").toString(), QString("overlap"));
 }

 void homeComposeIncludedByAlternateFileIsReadOnly() {
  QTemporaryDir dir; QVERIFY(dir.isValid());
  const QByteArray previousHome = qgetenv("HOME");
  const auto restore = qScopeGuard([&] {
      if (previousHome.isNull())
          qunsetenv("HOME");
      else
          qputenv("HOME", previousHome);
  });
  qputenv("HOME", dir.path().toUtf8());
  QFile included(dir.filePath(".XCompose"));
  QVERIFY(included.open(QIODevice::WriteOnly));
  const QByteArray entry = "<Multi_key> <x> : \"inherited\"\n";
  included.write(entry);
  included.close();
  QFile compose(dir.filePath("Alternate"));
  QVERIFY(compose.open(QIODevice::WriteOnly));
  compose.write("include \"%H/.XCompose\"\n");
  compose.close();
  Backend backend(nullptr, compose.fileName());
  QCOMPARE(backend.entries().size(), 1);
  QVERIFY(!backend.entries().first().toMap().value("editable").toBool());
  QVERIFY(!backend.deleteEntry("Multi_key x"));
  QVERIFY(included.open(QIODevice::ReadOnly));
  QCOMPARE(included.readAll(), entry);
 }

 void deletesPersonalShortcutsAsOneBatch() {
  QTemporaryDir dir; QVERIFY(dir.isValid());
  QFile included(dir.filePath("included"));
  QVERIFY(included.open(QIODevice::WriteOnly));
  included.write("<Multi_key> <s> : \"system\"\n");
  included.close();

  const QString path = dir.filePath("Compose");
  QFile file(path); QVERIFY(file.open(QIODevice::WriteOnly));
  file.write("include \"included\"\n# keep this note\n"
             "<Multi_key> <a> : \"first\"\n"
             "<Multi_key> <b> : \"second\"\n"
             "<Multi_key> <c> : \"third\"\n");
  file.close();
  Backend backend(nullptr, path);

  QVERIFY(!backend.deleteEntries({"Multi_key a", "Multi_key s"}));
  QVERIFY(!backend.actionError().isEmpty());
  QCOMPARE(backend.entries().size(), 4);

  QVERIFY(backend.deleteEntries({"Multi_key a", "Multi_key c"}));
  QCOMPARE(backend.entries().size(), 2);
  QFile saved(path); QVERIFY(saved.open(QIODevice::ReadOnly));
  const QByteArray contents = saved.readAll();
  QVERIFY(contents.contains("include \"included\""));
  QVERIFY(contents.contains("# keep this note"));
  QVERIFY(!contents.contains("<Multi_key> <a>"));
  QVERIFY(contents.contains("<Multi_key> <b>"));
  QVERIFY(!contents.contains("<Multi_key> <c>"));
  QCOMPARE(backend.entries().at(0).toMap().value("source").toString(), QString("Personal"));
  QCOMPARE(backend.entries().at(1).toMap().value("source").toString(), QString("System"));
  QVERIFY(!backend.deleteEntries({}));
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

 void enforcesXComposeOutputByteLimitAndFlagsExistingOversizedEntries() {
  QTemporaryDir dir; QVERIFY(dir.isValid());
  const QString path = dir.filePath("Compose");
  QFile initial(path); QVERIFY(initial.open(QIODevice::WriteOnly));
  const QByteArray existingLong(408, 'a');
  initial.write("<Multi_key> <t> : \"" + existingLong + "\"\n"
                "<Multi_key> <d> : \"" + QByteArray(300, 'b') + "\"\n");
  initial.close();

  Backend backend(nullptr, path);
  QCOMPARE(backend.maxOutputBytes(), 255);
  QCOMPARE(backend.byteCount(QStringLiteral("abc")), 3);
  QCOMPARE(backend.byteCount(QString::fromUtf8("\xF0\x9F\x94\xA5")), 4);
  QCOMPARE(backend.characterCount(QString::fromUtf8("\xF0\x9F\x94\xA5")), 1);

  QCOMPARE(backend.entries().size(), 2);
  QVariantMap triageRow;
  for (const auto &entry : backend.entries()) {
   const auto row = entry.toMap();
   if (row.value("keys") == "Multi_key t")
    triageRow = row;
  }
  QCOMPARE(triageRow.value("byteCount").toInt(), 408);
  QCOMPARE(triageRow.value("tooLong").toBool(), true);

  // Rejects saving over 255 UTF-8 bytes (ASCII and multi-byte).
  QVERIFY(!backend.saveEntry("", "Multi_key o", QString(256, QLatin1Char('x'))));
  QVERIFY(backend.actionError().contains("256"));
  QVERIFY(backend.actionError().contains("255"));

  const QString sixtyFourFire = QString::fromUtf8("\xF0\x9F\x94\xA5").repeated(64);
  QCOMPARE(backend.byteCount(sixtyFourFire), 256);
  QVERIFY(!backend.saveEntry("", "Multi_key f", sixtyFourFire));
  QVERIFY(backend.actionError().contains("256"));

  // Editing an oversized entry without shortening below 255 bytes is also rejected.
  QVERIFY(!backend.saveEntry("Multi_key t", "Multi_key t", QString(300, QLatin1Char('a'))));
  QVERIFY(backend.actionError().contains("300"));

  // Shortening to exactly 255 UTF-8 bytes succeeds and clears tooLong.
  const QString maxMultiByte = QString::fromUtf8("\xF0\x9F\x94\xA5").repeated(63) + QStringLiteral("abc");
  QCOMPARE(backend.byteCount(maxMultiByte), 255);
  QVERIFY(backend.saveEntry("Multi_key t", "Multi_key t", maxMultiByte));
  QCOMPARE(backend.actionError(), QString());

  // 255 newlines expand to 1020 escaped characters in the file, yet stay within 255 UTF-8 output bytes.
  const QString maxEscaped = QString(255, QLatin1Char('\n'));
  QCOMPARE(backend.byteCount(maxEscaped), 255);
  QVERIFY(backend.saveEntry("", "Multi_key n", maxEscaped));

  // Deleting an existing oversized entry still works.
  QVERIFY(backend.deleteEntry("Multi_key d"));

  for (const auto &entry : backend.entries()) {
   const auto row = entry.toMap();
   QCOMPARE(row.value("byteCount").toInt(), 255);
   QCOMPARE(row.value("tooLong").toBool(), false);
  }

  // Verify libxkbcommon composes both 255-byte entries.
  const QByteArray encodedPath = QFile::encodeName(path);
  FILE *composeFile = std::fopen(encodedPath.constData(), "r"); QVERIFY(composeFile);
  xkb_context *context = xkb_context_new(XKB_CONTEXT_NO_FLAGS); QVERIFY(context);
  xkb_compose_table *table = xkb_compose_table_new_from_file(
      context, composeFile, "en_US.UTF-8", XKB_COMPOSE_FORMAT_TEXT_V1, XKB_COMPOSE_COMPILE_NO_FLAGS);
  std::fclose(composeFile);
  QVERIFY(table);
  xkb_compose_state *state = xkb_compose_state_new(table, XKB_COMPOSE_STATE_NO_FLAGS); QVERIFY(state);

  QCOMPARE(xkb_compose_state_feed(state, XKB_KEY_Multi_key), XKB_COMPOSE_FEED_ACCEPTED);
  QCOMPARE(xkb_compose_state_feed(state, XKB_KEY_t), XKB_COMPOSE_FEED_ACCEPTED);
  QCOMPARE(xkb_compose_state_get_status(state), XKB_COMPOSE_COMPOSED);
  char output[512] = {};
  const int lenT = xkb_compose_state_get_utf8(state, output, sizeof(output));
  QCOMPARE(lenT, 255);
  QCOMPARE(QString::fromUtf8(output, lenT), maxMultiByte);

  xkb_compose_state_reset(state);
  QCOMPARE(xkb_compose_state_feed(state, XKB_KEY_Multi_key), XKB_COMPOSE_FEED_ACCEPTED);
  QCOMPARE(xkb_compose_state_feed(state, XKB_KEY_n), XKB_COMPOSE_FEED_ACCEPTED);
  QCOMPARE(xkb_compose_state_get_status(state), XKB_COMPOSE_COMPOSED);
  const int lenN = xkb_compose_state_get_utf8(state, output, sizeof(output));
  QCOMPARE(lenN, 255);
  QCOMPARE(QString::fromUtf8(output, lenN), maxEscaped);

  xkb_compose_state_unref(state);
  xkb_compose_table_unref(table);
  xkb_context_unref(context);
 }
};
QTEST_GUILESS_MAIN(ComposeTests)
#include "omaxcompose_tests.moc"
