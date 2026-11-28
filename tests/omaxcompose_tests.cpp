#include <QFile>
#include <QTemporaryDir>
#include <QtTest>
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
};
QTEST_GUILESS_MAIN(ComposeTests)
#include "omaxcompose_tests.moc"
