// SPDX-License-Identifier: MIT

#include "unholdstyle.h"

#include <QApplication>
#include <QLoggingCategory>
#include <QTimer>
#include <QWidget>
#include <QMouseEvent>
#include <QSettings>
#include <QStandardPaths>
#include <QStyleFactory>

static const char kStyleKey[] = "unhold";

// Debug output: QT_LOGGING_RULES="unhold.debug=true"
Q_LOGGING_CATEGORY(lcUnhold, "unhold", QtWarningMsg)

// ---------------------------------------------------------------------------
// PopupReleaseGuard
// ---------------------------------------------------------------------------

// The visible popup window under a global position, topmost first.
// Geometry rather than the event receiver decides, because while a popup is
// open Qt delivers every mouse event to the active popup, wherever it lands.
static QWidget *popupAt(const QPoint &globalPos)
{
    QWidget *active = QApplication::activePopupWidget();
    if (active && active->isVisible() && active->frameGeometry().contains(globalPos))
        return active;
    const auto tops = QApplication::topLevelWidgets();
    for (QWidget *w : tops) {
        if (w != active && w->isVisible() && w->windowType() == Qt::Popup
            && w->frameGeometry().contains(globalPos))
            return w;
    }
    return nullptr;
}

bool PopupReleaseGuard::eventFilter(QObject *watched, QEvent *event)
{
    const QEvent::Type type = event->type();
    if (type != QEvent::MouseButtonPress && type != QEvent::MouseButtonDblClick
        && type != QEvent::MouseButtonRelease)
        return false;
    if (!watched->isWidgetType()) {
        // QWindow-level delivery: this is where we can see which window the
        // window system actually sent the event to.
        if (auto *window = qobject_cast<QWindow *>(watched))
            trackWindowEvent(window, type, static_cast<QMouseEvent *>(event));
        return false;
    }

    const QPoint globalPos = static_cast<QMouseEvent *>(event)->globalPosition().toPoint();

    if (type != QEvent::MouseButtonRelease) {
        // Every press resets the state, so it can never go stale.
        m_pressedIn = popupAt(globalPos);
        return false;
    }

    // Qt may run application filters several times for one release (once
    // per widget while propagating), so this decision must not change state.
    QWidget *releasedIn = popupAt(globalPos);
    if (!releasedIn || releasedIn == m_pressedIn)
        return false; // not over a popup, or a real click inside it

    // The button went down somewhere else (taskbar, desktop, a chat message,
    // a parent menu, a menu bar...). Swallow the release: the popup stays
    // open and nothing is triggered.
    qCDebug(lcUnhold) << "swallowed release in" << releasedIn << "pressed in" << m_pressedIn.data();
    event->accept();
    return true;
}

void PopupReleaseGuard::trackWindowEvent(QWindow *window, QEvent::Type type, const QMouseEvent *event)
{
    const bool isPopup = window->type() == Qt::Popup;

    if (type != QEvent::MouseButtonRelease) {
        if (!isPopup && window->inherits("QQuickWindow")) {
            m_quickPressWindow = window;
            m_pressDevice = const_cast<QPointingDevice *>(event->pointingDevice());
        } else {
            m_quickPressWindow = nullptr;
        }
        return;
    }

    if (!m_quickPressWindow)
        return;
    if (!isPopup || window == m_quickPressWindow) {
        m_quickPressWindow = nullptr; // the press window gets its release normally
        return;
    }

    // A popup opened during the press and took the release, so the Quick
    // window's handlers still hold their grabs on the mouse and will ignore
    // the next press. After the current delivery finishes, undo that:
    //  - exclusive grabber (MouseArea etc.): drop the grab; it sees
    //    "canceled", not a click.
    //  - passive grabbers (TapHandler, as in Plasma's task manager): they
    //    ignore a dropped passive grab, so give them the missing release
    //    far outside the window; a TapHandler then un-presses without a tap.
    QPointer<QWindow> target = m_quickPressWindow;
    QPointer<QPointingDevice> device = m_pressDevice;
    const Qt::MouseButton button = event->button();
    m_quickPressWindow = nullptr;
    qCDebug(lcUnhold) << "release went to popup" << window << "- repairing" << target.data();
    QTimer::singleShot(0, this, [target, device, button] {
        if (!target)
            return;
        const QPointingDevice *dev = device ? device.data() : QPointingDevice::primaryPointingDevice();
        const QPointF local(-100000, -100000);
        QMouseEvent release(QEvent::MouseButtonRelease, local, local, target->mapToGlobal(local), button,
                            Qt::NoButton, Qt::NoModifier, dev);
        const QEventPoint &point = release.point(0); // the device's persistent mouse point
        if (QObject *grabber = release.exclusiveGrabber(point)) {
            qCDebug(lcUnhold) << "  dropping exclusive grab of" << grabber;
            release.setExclusiveGrabber(point, nullptr);
        }
        if (!release.passiveGrabbers(point).isEmpty()) {
            qCDebug(lcUnhold) << "  sending missed release to passive grabbers" << release.passiveGrabbers(point);
            QCoreApplication::sendEvent(target, &release);
        }
    });
}

// ---------------------------------------------------------------------------
// Base style selection
// ---------------------------------------------------------------------------

// Which style to wrap, in order of preference:
//   1. $UNHOLD_BASE_STYLE                       (per-app override / testing)
//   2. BaseStyle= in ~/.config/unholdrc          (written by `unhold-ctl enable`)
//   3. Breeze, then Fusion (Fusion is built into Qt, so this always succeeds)
static QString configuredBaseStyle()
{
    QString name = qEnvironmentVariable("UNHOLD_BASE_STYLE");
    if (name.isEmpty()) {
        const QString path =
            QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QLatin1String("/unholdrc");
        // kwriteconfig6 --group General writes "[General]", which QSettings'
        // INI format maps to top-level keys.
        name = QSettings(path, QSettings::IniFormat).value(QStringLiteral("BaseStyle")).toString();
    }
    return name.trimmed();
}

static QStyle *createBaseStyle()
{
    const QString candidates[] = {configuredBaseStyle(), QStringLiteral("Breeze"), QStringLiteral("Fusion")};
    for (const QString &name : candidates) {
        // Never wrap ourselves (infinite recursion), and never ask for the
        // platform default: with Unhold selected, that default is us.
        if (name.isEmpty() || name.compare(QLatin1String(kStyleKey), Qt::CaseInsensitive) == 0)
            continue;
        if (QStyle *s = QStyleFactory::create(name))
            return s;
        qWarning("Unhold: base style \"%s\" not found, trying next", qPrintable(name));
    }
    return nullptr; // unreachable in practice: Fusion is always built in
}

// ---------------------------------------------------------------------------
// UnholdStyle
// ---------------------------------------------------------------------------

UnholdStyle::UnholdStyle()
    : QProxyStyle(createBaseStyle())
    , m_guard(new PopupReleaseGuard(this))
{
}

void UnholdStyle::polish(QApplication *app)
{
    QProxyStyle::polish(app);
    app->removeEventFilter(m_guard); // polish can run more than once
    app->installEventFilter(m_guard);
}

void UnholdStyle::unpolish(QApplication *app)
{
    app->removeEventFilter(m_guard);
    QProxyStyle::unpolish(app);
}

// ---------------------------------------------------------------------------
// Plugin
// ---------------------------------------------------------------------------

QStyle *UnholdStylePlugin::create(const QString &key)
{
    if (key.compare(QLatin1String(kStyleKey), Qt::CaseInsensitive) == 0)
        return new UnholdStyle;
    return nullptr;
}
