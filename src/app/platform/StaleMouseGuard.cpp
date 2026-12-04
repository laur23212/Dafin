#include "app/platform/StaleMouseGuard.h"

#include <QEvent>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QTimer>
#include <QWindow>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace drift {

#ifdef Q_OS_WIN
namespace {

bool anyPhysicalButtonDown()
{
    // GetAsyncKeyState reports the physical button whatever the swap-buttons setting is, so the
    // list is every button, not "left" and "right".
    static const int kButtons[] = {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2};
    for (const int vk : kButtons) {
        if (GetAsyncKeyState(vk) & 0x8000)
            return true;
    }
    return false;
}

bool isQtTopLevel(HWND hwnd)
{
    const QWindowList windows = QGuiApplication::allWindows();
    for (const QWindow *window : windows) {
        if (window->isTopLevel() && reinterpret_cast<HWND>(window->winId()) == hwnd)
            return true;
    }
    return false;
}

} // namespace
#endif

StaleMouseGuard::StaleMouseGuard(QObject *parent)
    : QObject(parent)
{
    m_lastMoveCheck.start();
}

bool StaleMouseGuard::anyButtonDown()
{
#ifdef Q_OS_WIN
    return anyPhysicalButtonDown();
#else
    return QGuiApplication::mouseButtons() != Qt::NoButton;
#endif
}

bool StaleMouseGuard::releaseStaleCapture()
{
#ifdef Q_OS_WIN
    // GetCapture only ever answers for the calling thread, so a window that comes back is ours.
    const HWND captured = GetCapture();
    if (!captured || anyPhysicalButtonDown() || !isQtTopLevel(captured))
        return false;
    return ReleaseCapture() != 0;
#else
    return false;
#endif
}

bool StaleMouseGuard::eventFilter(QObject *watched, QEvent *event)
{
#ifdef Q_OS_WIN
    switch (event->type()) {
    case QEvent::MouseButtonRelease:
        // After Qt has finished with the release, which is what normally gives the mouse back.
        scheduleCheck(60);
        break;
    case QEvent::MouseMove: {
        // A move with no button down on a window that still holds the mouse is the sign that a
        // release was lost. Throttled: this runs for every move of a high-rate mouse.
        const auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->buttons() == Qt::NoButton && m_lastMoveCheck.elapsed() > 250) {
            m_lastMoveCheck.restart();
            scheduleCheck(0);
        }
        break;
    }
    case QEvent::WindowDeactivate:
    case QEvent::Leave:
        scheduleCheck(60);
        break;
    default:
        break;
    }
#else
    Q_UNUSED(event);
#endif
    return QObject::eventFilter(watched, event);
}

void StaleMouseGuard::scheduleCheck(int delayMs)
{
    if (m_checkPending)
        return;
    m_checkPending = true;
    QTimer::singleShot(delayMs, this, [this] {
        m_checkPending = false;
        releaseStaleCapture();
    });
}

} // namespace drift
