#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

// Dafin: glTF that is not a single .glb. A model clip keeps one file (bundling, relink and the
// Media panel all follow one path), so a .gltf with its sidecar .bin and textures, or a .zip that
// holds them (Sketchfab's "scene.gltf, scene.bin, textures/"), is packed into one .glb at import.
// The .glb carries the JSON unchanged except for where the bytes live: every buffer becomes one
// binary chunk, every external image a buffer view. Nothing is decoded, so whatever the loader
// accepts or refuses in the original (Draco included) it accepts or refuses in the .glb.

namespace drift::gltf {

// Same as the model loader's cap (kMaxModelFileBytes): a larger .glb would not load anyway.
inline constexpr qint64 kMaxPackageBytes = 128LL * 1024 * 1024;
inline constexpr qint64 kMaxJsonBytes = 32LL * 1024 * 1024;
inline constexpr int kMaxArchiveEntries = 4096;

// A .gltf file, or a .zip (not a Dafin project) with a .gltf at its root or one folder down.
bool isGltfPackagePath(const QString &path);

struct PackResult
{
    QByteArray glb;      // empty on failure
    QString error;       // why, in words a user can act on
    QStringList warnings; // what was patched over (a missing texture, …)
};

// Builds the .glb in memory. URIs must stay inside the package: an absolute path, a remote URL,
// a drive letter or a ".." that leaves the .gltf's folder (or the archive) is refused.
PackResult packGltf(const QString &path);

// packGltf, then writes destRoot/<content hash>/<name>.glb, where <name> is the zip's or the
// .gltf's base name. Content-addressed: packing the same model again reuses the file, so a project
// that already points at it never sees it rewritten. Returns the .glb path, or empty with `error`.
QString convertGltfPackage(const QString &path, const QString &destRoot, QString *error = nullptr,
                           QStringList *warnings = nullptr);

// <AppData>/models, where imports put the converted files.
QString convertedModelRoot();

} // namespace drift::gltf
