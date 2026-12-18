#pragma once

// Dafin: helpers for ops over controllers that report refusals only on the status line and run
// their work in the background (McpTracking.cpp, McpColor.cpp, McpAiFeatures.cpp).

#include "app/editor/AppController.h"

#include <QElapsedTimer>
#include <QEventLoop>
#include <QMetaObject>
#include <QObject>
#include <QString>
#include <QTimer>

namespace drift::mcp {

// The last warning or error the editor put on its status line while this object lived.
class MessageCapture
{
public:
    explicit MessageCapture(AppController *app)
        : m_app(app)
    {
        m_connection = QObject::connect(app, &AppController::lastMessageChanged, [this] {
            const QString severity = m_app->lastMessageSeverity();
            if (severity == QLatin1String("warning") || severity == QLatin1String("error"))
                m_text = m_app->lastMessage();
        });
    }
    ~MessageCapture() { QObject::disconnect(m_connection); }
    MessageCapture(const MessageCapture &) = delete;
    MessageCapture &operator=(const MessageCapture &) = delete;
    QString text() const { return m_text; }

private:
    AppController *m_app = nullptr;
    QMetaObject::Connection m_connection;
    QString m_text;
};

// Runs the event loop until `done` or `ms` elapse, checking every 50 ms. True when `done`.
template<typename Done>
bool waitFor(int ms, Done done)
{
    QElapsedTimer clock;
    clock.start();
    while (!done()) {
        if (clock.elapsed() >= ms)
            return false;
        QEventLoop loop;
        QTimer::singleShot(50, &loop, &QEventLoop::quit);
        loop.exec();
    }
    return true;
}

} // namespace drift::mcp
