#include "keycapture.h"

#include <QCoreApplication>
#include <QEvent>
#include <QKeyEvent>
#include <QMap>
#include <QString>
#include <xkbcommon/xkbcommon.h>

namespace {

QString keysymName(xkb_keysym_t keysym)
{
    if (keysym == XKB_KEY_NoSymbol)
        return {};

    char name[128] = {};
    const int length = xkb_keysym_get_name(keysym, name, sizeof(name));
    return length > 0 ? QString::fromLatin1(name, length) : QString();
}

QString fallbackKeysym(const QKeyEvent *event)
{
    static const QMap<int, QString> specialKeys = {
        {Qt::Key_Space, QStringLiteral("space")},
        {Qt::Key_Multi_key, QStringLiteral("Multi_key")},
        {Qt::Key_Return, QStringLiteral("Return")},
        {Qt::Key_Enter, QStringLiteral("KP_Enter")},
        {Qt::Key_Tab, QStringLiteral("Tab")},
        {Qt::Key_Backtab, QStringLiteral("ISO_Left_Tab")},
        {Qt::Key_Backspace, QStringLiteral("BackSpace")},
        {Qt::Key_Delete, QStringLiteral("Delete")},
        {Qt::Key_Insert, QStringLiteral("Insert")},
        {Qt::Key_Home, QStringLiteral("Home")},
        {Qt::Key_End, QStringLiteral("End")},
        {Qt::Key_Left, QStringLiteral("Left")},
        {Qt::Key_Right, QStringLiteral("Right")},
        {Qt::Key_Up, QStringLiteral("Up")},
        {Qt::Key_Down, QStringLiteral("Down")},
        {Qt::Key_PageUp, QStringLiteral("Page_Up")},
        {Qt::Key_PageDown, QStringLiteral("Page_Down")},
        {Qt::Key_Escape, QStringLiteral("Escape")},
        {Qt::Key_CapsLock, QStringLiteral("Caps_Lock")},
        {Qt::Key_Shift, QStringLiteral("Shift_L")},
        {Qt::Key_Control, QStringLiteral("Control_L")},
        {Qt::Key_Alt, QStringLiteral("Alt_L")},
        {Qt::Key_Meta, QStringLiteral("Super_L")},
        {Qt::Key_F1, QStringLiteral("F1")},
        {Qt::Key_F2, QStringLiteral("F2")},
        {Qt::Key_F3, QStringLiteral("F3")},
        {Qt::Key_F4, QStringLiteral("F4")},
        {Qt::Key_F5, QStringLiteral("F5")},
        {Qt::Key_F6, QStringLiteral("F6")},
        {Qt::Key_F7, QStringLiteral("F7")},
        {Qt::Key_F8, QStringLiteral("F8")},
        {Qt::Key_F9, QStringLiteral("F9")},
        {Qt::Key_F10, QStringLiteral("F10")},
        {Qt::Key_F11, QStringLiteral("F11")},
        {Qt::Key_F12, QStringLiteral("F12")}
    };

    const auto special = specialKeys.constFind(event->key());
    if (special != specialKeys.cend())
        return special.value();

    const QString text = event->text();
    if (!text.isEmpty()) {
        const uint codepoint = text.toUcs4().first();
        return keysymName(xkb_utf32_to_keysym(codepoint));
    }

    // Qt's Latin key values preserve a useful fallback for synthetic events
    // and platforms that do not expose a native keysym.
    if (event->key() >= Qt::Key_A && event->key() <= Qt::Key_Z)
        return keysymName(static_cast<xkb_keysym_t>(event->key()));
    if (event->key() >= 0x20 && event->key() <= 0x7e)
        return keysymName(static_cast<xkb_keysym_t>(event->key()));
    return {};
}

} // namespace

KeyCapture::KeyCapture(QObject *parent)
    : QObject(parent)
{
    if (QCoreApplication::instance())
        QCoreApplication::instance()->installEventFilter(this);
}

KeyCapture::~KeyCapture()
{
    if (QCoreApplication::instance())
        QCoreApplication::instance()->removeEventFilter(this);
}

void KeyCapture::setActive(bool active)
{
    if (m_active == active)
        return;
    m_active = active;
    emit changed();
}

QString KeyCapture::keysymForEvent(const QKeyEvent *event) const
{
    if (event->nativeVirtualKey() != 0) {
        const QString nativeName = keysymName(static_cast<xkb_keysym_t>(event->nativeVirtualKey()));
        if (!nativeName.isEmpty())
            return nativeName;
    }
    return fallbackKeysym(event);
}

bool KeyCapture::eventFilter(QObject *watched, QEvent *event)
{
    Q_UNUSED(watched);
    if (!m_active)
        return QObject::eventFilter(watched, event);

    if (event->type() == QEvent::ShortcutOverride) {
        auto *keyEvent = static_cast<QKeyEvent *>(event);
        if (keyEvent->key() == Qt::Key_Escape || !keyEvent->isAutoRepeat()) {
            event->accept();
            return true;
        }
        return false;
    }

    if (event->type() != QEvent::KeyPress)
        return false;

    auto *keyEvent = static_cast<QKeyEvent *>(event);
    if (keyEvent->key() == Qt::Key_Escape) {
        setActive(false);
        emit cancelRequested();
        event->accept();
        return true;
    }
    if (keyEvent->isAutoRepeat()) {
        event->accept();
        return true;
    }

    const Qt::KeyboardModifiers modifiers = keyEvent->modifiers();
    if (keyEvent->key() == Qt::Key_Shift || keyEvent->key() == Qt::Key_Control
        || keyEvent->key() == Qt::Key_Alt || keyEvent->key() == Qt::Key_AltGr
        || keyEvent->key() == Qt::Key_Meta || modifiers.testFlag(Qt::ControlModifier)
        || modifiers.testFlag(Qt::AltModifier) || modifiers.testFlag(Qt::MetaModifier)) {
        event->accept();
        return true;
    }

    const QString keysym = keysymForEvent(keyEvent);
    if (!keysym.isEmpty())
        emit keyCaptured(keysym);
    event->accept();
    return true;
}
