#pragma once

#include <QObject>

class QEvent;
class QKeyEvent;

class KeyCapture final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY changed)

public:
    explicit KeyCapture(QObject *parent = nullptr);
    ~KeyCapture() override;

    bool active() const { return m_active; }
    void setActive(bool active);

signals:
    void changed();
    void keyCaptured(const QString &keysym);
    void cancelRequested();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QString keysymForEvent(const QKeyEvent *event) const;

    bool m_active = false;
};
