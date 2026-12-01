// SPDX-License-Identifier: MIT
//
// Unhold: a Qt widget style that wraps your normal style (Breeze, Kvantum,
// Klassy, anything) and changes exactly one thing: a popup window (QMenu,
// or custom popups such as Telegram's menus) ignores a mouse release unless
// the button was also pressed inside that same popup.
// Press-drag-release ("hold RMB, drag to Close All, let go") therefore does
// nothing; you need a real click. All drawing is delegated to the wrapped
// style, so it looks identical.

#pragma once

#include <QPointer>
#include <QPointingDevice>
#include <QProxyStyle>
#include <QStylePlugin>
#include <QWindow>

class QMouseEvent;

// Application-wide event filter (installed on qApp when the style is
// applied). Works on any Qt::Popup window, not just QMenu.
//
// It also works around a Qt >= 6.8 / Plasma problem (KDE bugs 502721,
// 511826): when a Qt Quick window (e.g. the panel) opens a popup on mouse
// press, Qt delivers the matching release to the popup, so the Quick
// window's TapHandler stays "pressed" and ignores the next press. We hand
// the Quick window the release it missed, positioned outside the window so
// it cancels the gesture instead of counting as a click.
class PopupReleaseGuard : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void trackWindowEvent(QWindow *window, QEvent::Type type, const QMouseEvent *event);

    // Popup window under the most recent mouse press (null: not in a popup).
    QPointer<QWidget> m_pressedIn;
    // Qt Quick window that received the current press and may miss its release.
    QPointer<QWindow> m_quickPressWindow;
    QPointer<QPointingDevice> m_pressDevice;
};

class UnholdStyle : public QProxyStyle
{
    Q_OBJECT
public:
    UnholdStyle();

    using QProxyStyle::polish;
    using QProxyStyle::unpolish;
    void polish(QApplication *app) override;
    void unpolish(QApplication *app) override;

private:
    PopupReleaseGuard *m_guard;
};

class UnholdStylePlugin : public QStylePlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QStyleFactoryInterface_iid FILE "unhold.json")
public:
    QStyle *create(const QString &key) override;
};
