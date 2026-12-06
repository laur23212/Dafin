#pragma once

#include "engine/audio/analysis/LoudnessMeter.h"

#include <QString>

namespace drift {

// Dafin: analyzeLoudness over the first audio stream of a media file on disk (an export, say),
// decoded once and resampled to stereo float at the stream's own rate. Stops after
// `maxSeconds`. ok is false when the file has no audio stream or cannot be read. Blocking.
LoudnessReport analyzeFileLoudness(const QString &path, double maxSeconds = 3600.0);

} // namespace drift
