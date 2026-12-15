#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include <functional>

// Dafin AI music: songs and instrumentals made on this computer by ACE-Step 1.5, HeartMuLa or YuE2,
// all run by audio.cpp (github.com/0xShug0/audio.cpp, Apache-2.0), a C++ program on ggml, so no
// Python is involved. Each model and the program are Extras downloads (DirectAddons.cpp,
// appendAiMusic): the program provides kind "audiocpp", each model its own kind.
//
// One song is one run of audiocpp_cli: Dafin starts it with the request on the command line, it
// loads the model, writes a WAV and exits, so the memory is given back as soon as the song is done.
// The helpers here are free of Qt's GUI and of the app, so tst_aimusic can check them alone.
namespace dafin::music {

struct ModelInfo
{
    QString id;            // the add-on, "dafin.music.acestep15"
    QString family;        // audio.cpp's family, "ace_step"
    QString kind;          // the add-on's kind, "music-acestep"
    QString name;          // short, for the picker: "ACE-Step 1.5"
    QString license;       // SPDX id
    bool commercialUse = true; // false: the licence forbids commercial use (YuE2, CC BY-NC 4.0)
    bool needsLyrics = false;  // refuses to run without lyrics (HeartMuLa, YuE2)
    bool instrumental = false; // can make a song without vocals
    bool chooseLength = false; // the length is asked for (YuE2: it follows the lyrics)
    int defaultSeconds = 0;
    int maxSeconds = 0;
    double minVramGb = 0;  // below this the song is made on the processor
    double goodVramGb = 0; // below this (and from minVramGb) audio.cpp's memory saver is on
    double minRamGb = 0;   // on the processor: less than this and the model does not fit
    double approxGb = 0;   // download size, for the cards
};

// ACE-Step 1.5, HeartMuLa, YuE2, in that order.
const QList<ModelInfo> &models();
const ModelInfo *model(const QString &id);

struct Request
{
    QString modelId;
    QString style;  // "dreamy synth pop, female vocal, 100 bpm"
    QString lyrics; // [Verse] / [Chorus] sections are passed on as written
    int seconds = 0;
    bool instrumental = false;
    qint64 seed = -1; // -1: a new one each time
};

// Empty when the request can be made; otherwise what to fix, for the user.
QString validate(const ModelInfo &info, const Request &request);

// Where a song is made on this computer. `vramGb` and `ramGb` are 0 when unknown.
enum class Placement { GraphicsCard, GraphicsCardSaver, Processor, TooBig };
Placement placementFor(const ModelInfo &info, double vramGb, double ramGb, bool graphicsEngine,
                       bool forceProcessor = false);
// "gpu", "gpu-saver", "cpu", "too-big", for QML.
QString placementName(Placement placement);

// audiocpp_cli's arguments for one song written to `outPath` (a .wav).
QStringList arguments(const ModelInfo &info, const Request &request, const QString &modelPath,
                      Placement placement, const QString &outPath, int threads);

// The installed program and its kind of build: the graphics-card (Vulkan) build is preferred.
// Empty when neither is installed. DAFIN_AUDIOCPP overrides it.
QString enginePath(bool *graphicsBuild = nullptr);
// What --model gets: the .gguf file (ACE-Step, HeartMuLa) or the folder with the model, its VAE
// and its small files (YuE2). Empty when the model is not installed (or a piece is missing).
QString modelPath(const ModelInfo &info);
// Same, from an add-on folder, for the tests.
QString modelPathIn(const ModelInfo &info, const QStringList &roots);

// A rough time for one song, in seconds, to show progress against; the true time is unknown.
double estimateSeconds(const ModelInfo &info, const Request &request, Placement placement);

// A line of the program's log turned into something to show, or empty to keep the last one.
QString statusFromLog(const QString &line);
// The program's last lines turned into one message for the user.
QString errorFromLog(const QString &tail, int exitCode);

// Runs one song. Blocks (a worker thread). `progress` gets 0..1 and a status line; `cancelled`
// is polled. Returns an empty string on success, else the error for the user ("" and the file
// at outPath). Cancelling deletes the partial file and returns "cancelled".
QString run(const QString &exe, const QStringList &args, const QString &outPath, double estimate,
            const std::function<void(double, const QString &)> &progress,
            const std::function<bool()> &cancelled);

} // namespace dafin::music
