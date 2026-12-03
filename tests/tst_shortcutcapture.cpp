// Runs tests/qml/shortcutcapture/*.qml against ShortcutCaptureField.qml (see that file).
#include <QQmlEngine>
#include <QtQuickTest>

class Setup : public QObject
{
    Q_OBJECT
public slots:
    void qmlEngineAvailable(QQmlEngine *engine) { engine->addImportPath(QStringLiteral(SHORTCUTCAPTURE_IMPORTS)); }
};

QUICK_TEST_MAIN_WITH_SETUP(shortcutcapture, Setup)
#include "tst_shortcutcapture.moc"
