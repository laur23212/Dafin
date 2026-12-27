#pragma once

#include "core/project/SubtitleCue.h"

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

#include <functional>
#include <vector>

// Dafin: AI › Improve accent, the part without the editor. Two ways to change the accent of a voice
// recording, both run by audio.cpp (the engine AI music uses), on this computer:
//
//  - A chosen accent (American, British, …): speech recognition writes down what is said and when,
//    Kokoro reads each phrase in a native voice of that accent, at the speaker's own pace and on the
//    phrase's own start, and Chatterbox's voice conversion turns that reading back into the speaker's
//    voice. The accent is really the chosen one. What happens to the melody is a choice of its own,
//    see Melody.
//  - Neutral: AuK (Tencent) edits the recording itself, "remove the accent", keeping the voice, the
//    delivery and every pause. It cannot be told which accent to go to, and needs a graphics card.
//
// Either way the result is exactly as long as the recording, so it stays in sync with the picture.
// Everything here is free of the editor, so tst_accent can check it with a stand-in program.
namespace dafin::accent {

constexpr int kRate = 24000; // what all three models write, mono

struct Accent
{
    QString id;       // "en-us", "neutral"
    QString name;     // "American English"
    QString hint;     // one line for the panel
    QString language; // the recording's language, as Whisper names it; empty: any
    QString reader;   // Kokoro's language code
    QString woman;    // Kokoro's voices
    QString man;
    bool neutral = false;
};

const QList<Accent> &accents();
const Accent *accent(const QString &id);

// Whose melody a chosen accent has (the neutral one always keeps the speaker's).
enum class Melody {
    Reader,    // the native reader's
    Own,       // the speaker's pitch and emphasis laid over the reading (AccentIntonation.h)
    Performed, // Vevo2 says the phrase again, following the speaker's melody; non-commercial licence
};
// Vevo2 learned six languages; three of them are among the accents.
bool performs(const Accent &accent);

// The programs and models an accent runs on; empty paths are what is missing.
struct Tools
{
    QString exe;           // audiocpp_cli
    bool graphics = false; // it is the graphics-card (Vulkan) build
    QString reader;        // Kokoro, a .gguf
    QString matcher;       // Chatterbox, a .gguf
    QString editor;        // AuK, a folder
    QString performer;     // Vevo2, a .gguf
    QString espeakLibrary; // pronunciation for Kokoro (every language but Chinese)
    QString espeakData;
};
Tools installedTools();
// The add-on folder holds every piece AuK needs.
bool editorComplete(const QString &folder);
bool ready(const Accent &accent, Melody melody, const Tools &tools);

// Where the heavy step runs. vramGb and ramGb are 0 when unknown.
enum class Place { Card, CardSaver, Processor, TooSmall };
Place placeFor(const Accent &accent, Melody melody, bool graphicsBuild, double vramGb, double ramGb);

// One phrase of the recording, in seconds from its start.
struct Phrase
{
    double start = 0;
    double end = 0;
    QString text;
};
// Speech recognition's subtitle lines joined into phrases: up to the end of a sentence, a pause or
// about eight seconds, so a native reader has a whole thought to read and the timing cannot drift.
QList<Phrase> phrasesFromCues(const QList<drift::SubtitleCue> &cues);

struct Span
{
    qint64 from = 0;
    qint64 to = 0;
};
// Cuts [0, pcm.size()) into pieces of at most maxSeconds, each cut at the quietest moment near the
// end of its piece and no piece (but an only one) shorter than minSeconds.
QList<Span> splitAtPauses(const std::vector<float> &pcm, int rate, double maxSeconds, double minSeconds);

// The loudness (RMS) of the parts where somebody speaks; 0 for silence.
double speechLevel(const std::vector<float> &pcm, int rate, qint64 from = 0, qint64 to = -1);
// The speaker's usual pitch in Hz, 0 when none is heard. Picks a man's or a woman's reading voice.
double medianPitch(const std::vector<float> &pcm, int rate);
// The `seconds` of the recording with the most speech in them: the sample the voice is copied from.
std::vector<float> voiceSample(const std::vector<float> &pcm, int rate, double seconds);
// Without the silence at both ends.
std::vector<float> trimmed(const std::vector<float> &pcm, int rate);
// How fast to read a phrase that takes `natural` seconds unhurried, was said in `wanted` seconds and
// has `room` seconds before the next one.
double readingSpeed(double natural, double wanted, double room);

// A mono WAV, 16 bit.
bool writeWav(const QString &path, const std::vector<float> &pcm, int rate);

// One recording to convert. `pcm` is the original at kRate; `made` comes out just as long.
struct Recording
{
    std::vector<float> pcm;
    std::vector<float> sample;  // speech to copy the voice from; empty: taken from pcm
    QList<Phrase> phrases;      // chosen accents only
    std::vector<float> made;
};

// The arguments every run shares, for the tests; `requests` and `outDir` are the batch's files.
QStringList readerArguments(const Tools &tools, const QString &requests, const QString &outDir, int threads);
QStringList matcherArguments(const Tools &tools, Place place, const QString &requests, const QString &outDir,
                             int threads);
QStringList editorArguments(const Tools &tools, Place place, const QString &requests, const QString &outDir,
                            int threads);
QStringList performerArguments(const Tools &tools, Place place, const QString &requests, const QString &outDir,
                               int threads);

using Progress = std::function<void(double fraction, const QString &status)>;
using Cancelled = std::function<bool()>;

// Converts every recording. Blocks (a worker thread). Returns an empty string on success,
// "cancelled", or the error for the user.
QString convert(const Accent &accent, Melody melody, const Tools &tools, Place place,
                QList<Recording> &recordings, const Progress &progress, const Cancelled &cancelled);

} // namespace dafin::accent
