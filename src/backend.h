#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>

class Backend final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList entries READ entries NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString actionError READ actionError NOTIFY changed)

public:
    explicit Backend(QObject *parent = nullptr, const QString &composeFile = {});

    QVariantList entries() const;
    QString error() const;
    QString actionError() const;

    Q_INVOKABLE void reload();
    Q_INVOKABLE bool saveEntry(const QString &oldKeys, const QString &keys, const QString &value);
    Q_INVOKABLE bool deleteEntry(const QString &keys);

signals:
    void changed();

private:
    QString m_composeFile;
    QVariantList m_entries;
    QString m_error;
    QString m_actionError;
};
