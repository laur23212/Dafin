#pragma once

#include <QColor>
#include <QObject>
#include <QPointer>

#include <QQuickTextDocument>
class QSyntaxHighlighter;

// Dafin: colours a speech script as it is typed (SpeechScriptEditor.qml). A tone ([furious]…)
// colours its words, a reading style ([news]…) tints the background behind them, emphasis
// ([stress]…) is a yellow highlight behind its words (so a word can be furious and stressed), a suggestion from
// the AI ([~id]) is drawn the same but faded and in italics, and the tags themselves are small and
// dim so the words stay readable. Colours come from drift::speechTones().
class SpeechScriptHighlighter : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QQuickTextDocument *document READ document WRITE setDocument NOTIFY documentChanged)
    // The colour of the tags, from the theme.
    Q_PROPERTY(QColor tagColor READ tagColor WRITE setTagColor NOTIFY tagColorChanged)
    // On a light background tone colours are drawn darker, so pale shades stay readable.
    Q_PROPERTY(bool lightBackground READ lightBackground WRITE setLightBackground NOTIFY lightBackgroundChanged)

public:
    explicit SpeechScriptHighlighter(QObject *parent = nullptr);
    ~SpeechScriptHighlighter() override;

    QQuickTextDocument *document() const { return m_document; }
    void setDocument(QQuickTextDocument *document);
    QColor tagColor() const;
    void setTagColor(const QColor &color);
    bool lightBackground() const { return m_light; }
    void setLightBackground(bool light);

signals:
    void documentChanged();
    void tagColorChanged();
    void lightBackgroundChanged();

private:
    QPointer<QQuickTextDocument> m_document;
    QSyntaxHighlighter *m_highlighter = nullptr;
    bool m_light = false;
};
