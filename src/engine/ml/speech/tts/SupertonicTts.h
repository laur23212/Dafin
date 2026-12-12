#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>
#include <vector>

namespace drift {

// First root under the search paths that holds a complete Supertonic 3 download: onnx/ with the
// four graphs, tts.json and unicode_indexer.json, and at least one voice in voice_styles/. Empty
// when none does. Override with DAFIN_SUPERTONIC_MODEL_DIR.
QString resolveSupertonicModelDir();

// Supertonic 3 (Supertone Inc., OpenRAIL-M) on ONNX Runtime: 31 languages including Romanian,
// fixed preset voices, no copying of a voice from a recording. Small (about 400 MB) and fast
// enough on a processor. Synchronous and not thread-safe: run it off the GUI thread, one instance
// per worker. See SupertonicCore.h for the pipeline.
class SupertonicTts
{
public:
    static constexpr int kSampleRate = 44100;

    struct Voice
    {
        QString id;   // file name without .json: "F1", "M3"
        QString name; // "Female 1", "Male 3"
    };

    struct Options
    {
        float speed = 1.05f;      // the reference's default; Dafin's pace multiplies it
        int steps = 8;            // estimator passes: more is slower and a little cleaner
        quint32 seed = 0;         // a take's seed, so the same take sounds the same again
        double gapSeconds = 0.3;  // silence between sentence chunks, as the reference
    };

    SupertonicTts();
    ~SupertonicTts();

    bool load(QString *err);
    QString modelDir() const;

    // The languages Supertonic speaks (ISO 639-1), without the language-agnostic "na".
    static QStringList supportedLanguages();
    // The preset voices of the installed download, sorted; empty when it is not installed.
    QList<Voice> voices() const;

    // Text as the model is given it: Romanian s and t with a cedilla made into the comma-below
    // letters (or the other way round, whichever the model's alphabet has), „ and ‟ made into ",
    // then NFKD, as Supertone's own Python code does.
    static QString normalizeForModel(const QString &text, bool modelKnowsCommaBelow);
    // Paragraphs, then sentences, packed into chunks of at most 300 characters (120 for Korean and
    // Japanese), the reference's limits. Abbreviations such as "Dr." do not end a sentence.
    static QStringList splitForSynthesis(const QString &text, const QString &lang);

    // 44.1 kHz mono. progress(0..1) returning false cancels: empty result, *err untouched.
    std::vector<float> synthesize(const QString &text, const QString &lang, const QString &voiceId,
                                  const Options &options, const std::function<bool(double)> &progress,
                                  QString *err);

    // Characters of the last synthesize() the model has no letter for (they were left out), so
    // the caller can say so. Empty when every character was read.
    QString unreadCharacters() const;

    SupertonicTts(const SupertonicTts &) = delete;
    SupertonicTts &operator=(const SupertonicTts &) = delete;

private:
    struct Impl;
    std::unique_ptr<Impl> d;
};

} // namespace drift
