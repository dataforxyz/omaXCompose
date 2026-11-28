#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>

class Backend final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList entries READ entries NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)

public:
    explicit Backend(QObject *parent = nullptr, const QString &composeFile = {});

    QVariantList entries() const;
    QString error() const;

    Q_INVOKABLE void reload();

signals:
    void changed();

private:
    QString m_composeFile;
    QVariantList m_entries;
    QString m_error;
};
