#pragma once

#include <QObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantList>

class QProcess;
class QTimer;

struct ComposeSequenceDefinition {
    QString names;
    QString canonical;
    bool personal = false;
    int lineIndex = -1;
};

class Backend final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList entries READ entries NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString actionError READ actionError NOTIFY changed)
    Q_PROPERTY(bool editConflict READ editConflict NOTIFY changed)
    Q_PROPERTY(bool personalFileReadable READ personalFileReadable NOTIFY changed)
    Q_PROPERTY(QVariantMap trayIcon READ trayIcon NOTIFY trayIconChanged)
    Q_PROPERTY(bool canApply READ canApply CONSTANT)
    Q_PROPERTY(int maxOutputBytes READ maxOutputBytes CONSTANT)
    Q_PROPERTY(bool applying READ applying NOTIFY changed)
    Q_PROPERTY(QString applyError READ applyError NOTIFY changed)

public:
    explicit Backend(QObject *parent = nullptr, const QString &composeFile = {},
                     const QString &omarchyCommand = {});

    QVariantList entries() const;
    QString error() const;
    QString actionError() const;
    bool editConflict() const { return m_editConflict; }
    bool personalFileReadable() const { return m_personalFileReadable; }
    QVariantMap trayIcon() const { return m_trayIcon; }
    Q_INVOKABLE void refreshTrayIcon() { runPluginCommand("list"); }
    Q_INVOKABLE void setTrayIcon(bool enabled) { runPluginCommand(enabled ? "enable" : "disable"); }
    bool canApply() const;
    int maxOutputBytes() const;
    bool applying() const;
    QString applyError() const;

    Q_INVOKABLE void reload();
    Q_INVOKABLE int characterCount(const QString &text) const;
    Q_INVOKABLE int byteCount(const QString &text) const;
    Q_INVOKABLE bool saveEntry(const QString &oldKeys, const QString &keys, const QString &value);
    Q_INVOKABLE QVariantMap sequenceConflict(const QString &oldKeys, const QString &keys) const;
    Q_INVOKABLE bool deleteEntry(const QString &keys);
    Q_INVOKABLE bool deleteEntries(const QStringList &keys);
    Q_INVOKABLE bool applyChanges();

signals:
    void trayIconChanged();
    void changed();
    void applyFinished(bool success);

private:
    void runPluginCommand(const QString &command);
    QVariantMap m_trayIcon;
    QString m_composeFile;
    QVariantList m_entries;
    QList<ComposeSequenceDefinition> m_sequences;
    QString m_error;
    QString m_actionError;
    QString m_omarchyCommand;
    QString m_applyError;
    QProcess *m_applyProcess = nullptr;
    QTimer *m_applyTimeout = nullptr;
    bool m_applying = false;
    bool m_editConflict = false;
    bool m_personalFileReadable = true;
};
