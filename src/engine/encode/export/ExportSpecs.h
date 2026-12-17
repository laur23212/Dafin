#pragma once

#include "core/project/Project.h"

#include <QList>
#include <QString>
#include <QVariantList>

// Dafin: what the files on the timeline are made of, for the Export window's "Match my files" and
// "Recommended" (the arithmetic is in ExportSuggest.js).

// One media file as the timeline uses it. Time on hidden tracks, and sound that is muted, is left out:
// it is not in the export.
struct ExportFileUse
{
    QString path;
    QString name;
    drift::TimeUs pictureUs = 0;
    drift::TimeUs soundUs = 0;
    // Fastest rate its picture plays at, 1 at most. A 100 fps file slowed to a quarter shows 25 new
    // frames a second, so it does not ask for a 100 fps export.
    double rate = 0.0;
    int audioStream = 0; // among the file's audio streams
};

// The video and audio files the timeline plays, nested compositions included, in timeline order.
QList<ExportFileUse> exportFileUses(const drift::Project &project);

// Opens each file (headers only, no decoding) and returns one map per readable file: name, width,
// height, fps, videoKbps, audioKbps, audioLossless, pictureSeconds, soundSeconds, rate. A bitrate the
// file does not state is 0. Blocking: call it off the GUI thread. Results are kept per file version.
QVariantList exportFileSpecs(const QList<ExportFileUse> &uses);
