#pragma once

#include <QImage>
#include <QSize>
#include <QString>

#include <vector>

// Dafin: native reader for the two high-dynamic-range picture formats FFmpeg and Qt cannot show
// (Poly Haven's HDRIs and textures arrive as .exr and .hdr).
//
//  * OpenEXR (.exr): scanline files, half / float samples, NO, RLE, ZIPS, ZIP, PIZ, PXR24 and
//    B44/B44A and DWAA/DWAB compression (the last two for half-float channels, which is what
//    Poly Haven's normal and roughness maps use). FFmpeg's EXR decoder returns a black picture for
//    float PIZ files (the common Poly Haven HDRI) and fails on DWA, so for .exr this reader goes
//    first. Not read: tiled files, deep data, multipart files, subsampled channels, DWA channels
//    stored as float. Each comes back as an error message instead of a wrong picture.
//  * Radiance RGBE (.hdr): flat and run-length scanlines, every orientation.
//
// Decoding streams: one block of rows at a time is expanded and added into the output cell it
// lands in, so a 8K HDRI shown as a thumbnail never holds the whole float picture in memory.
namespace drift {

struct HdrFloatImage
{
    int width = 0;
    int height = 0;
    int sourceWidth = 0;   // the file's own size when the picture was reduced to fit a box
    int sourceHeight = 0;
    bool hasAlpha = false; // true when the file carries an A channel
    // width * height * 4 floats, linear scene-referred, in the file's primaries (Rec.709 for
    // every Poly Haven file). Alpha is straight, as stored; 1 when the file has none.
    std::vector<float> rgba;
};

// Whether the suffix is one this reader owns ("exr", "hdr"; case-insensitive).
bool isHdrStillSuffix(const QString &path);

// Header only: the picture's size, or an empty QSize when the file is not a readable .exr/.hdr.
QSize hdrImageSize(const QString &path, QString *error = nullptr);

// Linear float pixels. maxWidth/maxHeight fit the picture into that box (area average, never
// upscaled); 0 for either means no bound, except that a side above 8192 is always reduced so a
// huge file cannot exhaust memory. Returns false and fills `error` (a short sentence a person can
// read) when the file cannot be read.
bool readHdrFloatImage(const QString &path, int maxWidth, int maxHeight, HdrFloatImage *out,
                       QString *error = nullptr);

// How scene-linear values become a picture on screen. Pictures whose brightest value is at most
// 1 (ordinary textures, masks, normal maps) are only gamma-encoded; brighter ones (HDRIs) are
// exposed from their average brightness and passed through a filmic curve, so a sky 60 times
// brighter than white shows detail instead of a white hole.
QImage toneMapHdrImage(const HdrFloatImage &image);

// readHdrFloatImage + toneMapHdrImage. A null QImage on failure.
QImage decodeHdrImage(const QString &path, int maxWidth, int maxHeight, QString *error = nullptr);

} // namespace drift
