#pragma once

#include <QElapsedTimer>
#include <QObject>

namespace drift {

// Windows only; a no-op everywhere else.
//
// A window takes the mouse for itself (SetCapture) while a button is held, so a drag keeps
// receiving moves outside it, and gives it back when the last button goes up. If that hand-back is
// ever missed the whole desktop pays for it: the next click anywhere, Explorer included, is
// delivered to this window instead of the one under the pointer, so a double-click needs a click
// to spare and the cursor stays whatever this window last set.
//
// This watches the app's own mouse traffic and, once every physical button is up, releases a
// capture one of our windows still holds. It never touches a capture while a button is down, nor
// one held by a window that is not a Qt top-level (a native menu, a system dialog).
class StaleMouseGuard : public QObject
{
    Q_OBJECT

public:
    explicit StaleMouseGuard(QObject *parent = nullptr);

    // Releases a stale capture right now. True when one was released.
    static bool releaseStaleCapture();

    // Whether a mouse button is physically down. On Windows this asks the system rather than Qt,
    // because the case of interest is Qt's own idea of the buttons having gone stale.
    static bool anyButtonDown();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void scheduleCheck(int delayMs);

    bool m_checkPending = false;
    QElapsedTimer m_lastMoveCheck;
};

} // namespace drift
