#include "app/assistant/LocalLlm.h"

#if !defined(Q_OS_ANDROID) && !defined(Q_OS_WASM)

#include "engine/addons/AddonRegistry.h"

#include <QApplication>
#include <QCoreApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWidget>

// Desktop only (Widgets): the window behind the "Qwen Chat" shortcut.
namespace dafin::assistant {

// ---- `Dafin --ai-chat` ------------------------------------------------------------------------

int runChatLauncher(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("Dafin"));
    QCoreApplication::setOrganizationName(QStringLiteral("Dafin"));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/app/drift.png")));
    drift::addon::reloadAddonRegistry();

    LocalLlm llm(nullptr);
    QWidget window;
    window.setWindowTitle(QStringLiteral("Qwen Chat"));
    window.setMinimumWidth(420);
    auto *layout = new QVBoxLayout(&window);
    auto *intro = new QLabel(QObject::tr(
        "You can chat with Qwen separately from Dafin on a ChatGPT-style page in your browser. You can't "
        "edit in Dafin from there, but you can ask Qwen anything.\n\n"
        "Qwen runs on this computer: nothing is uploaded. While it runs, the computer can feel slower."));
    intro->setWordWrap(true);
    auto *status = new QLabel;
    status->setWordWrap(true);
    auto *buttons = new QHBoxLayout;
    auto *open = new QPushButton(QObject::tr("Open the chat page"));
    auto *quit = new QPushButton(QObject::tr("Stop Qwen and close"));
    buttons->addWidget(open);
    buttons->addStretch();
    buttons->addWidget(quit);
    layout->addWidget(intro);
    layout->addWidget(status);
    layout->addLayout(buttons);

    const auto refresh = [&] {
        open->setEnabled(llm.state() == QLatin1String("ready"));
        status->setText(llm.state() == QLatin1String("ready")
                            ? QObject::tr("Qwen is running (%1). The chat page is at %2")
                                  .arg(llm.statusText().toLower(), llm.baseUrl().chopped(3))
                            : llm.statusText());
    };
    QObject::connect(&llm, &LocalLlm::stateChanged, &window, refresh);
    QObject::connect(open, &QPushButton::clicked, &llm, &LocalLlm::openChat);
    QObject::connect(quit, &QPushButton::clicked, &app, &QApplication::quit);

    if (!llm.anyModelInstalled()) {
        status->setText(QObject::tr("No Qwen model is installed yet. Open Dafin, then the AI tab › Local AI chat, "
                                    "and pick a model."));
    } else {
        llm.openChat(); // starts Qwen, then opens the page
        refresh();
    }
    window.show();
    const int code = app.exec();
    llm.stop();
    return code;
}

} // namespace dafin::assistant

#endif // !Q_OS_ANDROID && !Q_OS_WASM
