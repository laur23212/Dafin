#pragma once

#include <QByteArrayView>
#include <QDateTime>
#include <QIODevice>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

#include <functional>
#include <optional>

// The .drift container: a whole project as one transferable file.
//
//   0    "DRIFTPRJ"          8   magic
//   8    containerVersion    4   uint32 LE, currently 1 — framing revision, not the format semver
//   12   manifestStored      4   uint32 LE
//   16   manifestRaw         4   uint32 LE
//   20   manifestSha256     32   over the *uncompressed* manifest
//   52   manifest            n   one zstd frame: UTF-8 JSON (see BundleInfo)
//        blobs               …   concatenated, each raw or its own zstd frame
//        blobHashes        32*N  SHA-256 of each blob's uncompressed bytes, in manifest order
//
// Blob offsets in the manifest are relative to the start of the blob region (52 + manifestStored),
// not to the file. Absolute offsets would be circular: the manifest states them, and its own
// compressed length is what shifts them.
//
// Unlike .driftpkg this is not signed — a user document is not distributed code — and it does not
// compress solidly: H.264/FLAC/JPEG bytes gain nothing from zstd, so media is stored raw at
// absolute offsets and only text (the manifest, face-track JSON) is compressed. Storing raw at
// known offsets also keeps a future read-in-place AVIO path possible.
//
// Hashes live in a trailer rather than the manifest so writing is a single pass: the layout only
// needs each file's size, which stat gives, while the digest falls out of the copy.

namespace drift::bundle {

// Bumped only by this file. Major is the compatibility gate: a reader refuses a larger major and
// warns on a larger minor.
inline constexpr int kFormatMajor = 1;
inline constexpr int kFormatMinor = 2;
inline constexpr int kFormatPatch = 0;

QString formatVersionString();

// An addon the project depends on at render time, recorded so opening elsewhere can offer to
// install it instead of silently dropping the effect.
struct AddonRef
{
    QString id;
    QString version;
    QString name;
    QStringList kinds;
};

// Source media is the only thing that can be referenced instead of embedded; derived artifacts are
// always embedded, because they live in a volatile app-data cache the user never backs up.
enum class MediaRole { Source, Matte, FaceTrack, Model3d, Depth, Stabilized };

QString mediaRoleToString(MediaRole role);
MediaRole mediaRoleFromString(const QString &role);

struct MediaEntry
{
    QString originalPath; // the path as the document records it; the remap key on load
    QString fileName;     // relative path inside the extraction dir; unique across the bundle
    // A file a document (Lottie image, SVG <image>, Lottie font) loads relative to its own
    // directory: the originalPath of that document. Such a file is embedded only alongside the
    // document, and both land in one folder with the same relative layout, since the document's
    // bytes name it by that relative path. It gets no pathRemap entry of its own.
    QString resourceOf;
    MediaRole role = MediaRole::Source;
    bool embedded = false;
    int blob = -1; // index into the blob table, -1 when referenced. Assigned by write().
};

struct BundleInfo
{
    QString formatVersion;
    QString appVersion;

    QString projectId;
    QString title;
    QString author;
    QString description;
    QDateTime createdAt;
    QDateTime modifiedAt;

    QList<AddonRef> addons;
    QList<MediaEntry> media;
    QJsonObject document; // exactly what AppController::serializeProjectJson() produced
    quint64 embeddedBytes = 0;
};

struct WriteRequest
{
    QJsonObject document;
    // Dafin: the document's "undoHistory" member, kept out of `document` because it holds every
    // kept undo state as a whole project (~700 MB of JSON at 900 clips and 200 steps, and a save
    // peaked 4.6 GB building it). write() streams it into the manifest one state at a time through
    // `writeHistory`; writers that need the whole object (ZIP) call documentWithHistory(), which
    // uses `historyObject`. Both unset: no history.
    std::function<bool(const std::function<bool(QByteArrayView)> &write)> writeHistory;
    std::function<QJsonObject()> historyObject;

    QString projectId;
    QString title;
    QString author;
    QString description;
    QDateTime createdAt;
    QDateTime modifiedAt;

    QList<AddonRef> addons;
    // `blob` and `fileName` are assigned by write(); callers set originalPath, role and embedded.
    QList<MediaEntry> media;
};

// Return false to abort. Aborting a write leaves any previous file at `path` untouched.
using ProgressFn = std::function<bool(qint64 done, qint64 total)>;

// `document` with "undoHistory" built in full from `historyObject`, for writers that need it whole.
QJsonObject documentWithHistory(const WriteRequest &request);

// Stored (compressed) size ceiling and a larger decompressed ceiling for the manifest and for any
// text compressed with compressText; both are enforced when reading.
inline constexpr quint64 kMaxStoredSize = 256ull * 1024 * 1024;
inline constexpr quint64 kMaxDecompressedSize = 1024ull * 1024 * 1024;

// One zstd frame with long-distance matching and a window of at most 2^27, for text with long
// range redundancy (the manifest, the recovery snapshot). Empty on failure.
QByteArray compressText(const QByteArray &raw, int level = 10);
bool isCompressedText(const QByteArray &data);
// A frame that states its content size (compressText) is decoded in one call; one that does not
// (TextCompressStream) is decoded as a stream, within the same ceiling.
bool decompressText(const QByteArray &stored, QByteArray *out, QString *error);

// Dafin: compressText's format written piece by piece, for text too large to hold whole. The
// recovery snapshot is the project plus every kept undo state, each a whole project: at 900 clips
// that is ~350 MB of JSON, and building it as one QJsonObject and one QByteArray peaked well over
// a gigabyte every autosave. Pieces go straight to `out`; the frame does not state its content
// size (decompressText reads it as a stream). `windowLog` bounds the matching window (and the
// compressor's memory): a little more than one undo state is enough to find the previous one.
class TextCompressStream
{
public:
    TextCompressStream(QIODevice *out, int level, int windowLog);
    ~TextCompressStream();
    TextCompressStream(const TextCompressStream &) = delete;
    TextCompressStream &operator=(const TextCompressStream &) = delete;

    bool write(QByteArrayView text);
    bool finish(); // flushes the frame's end; false if anything failed
    qint64 rawBytes() const { return m_raw; }
    // A window that holds `pieceBytes` (one state) about twice, within zstd's 2^20..2^27.
    static int windowLogFor(qint64 pieceBytes);

private:
    bool pump(QByteArrayView text, bool end);

    QIODevice *m_out = nullptr;
    void *m_ctx = nullptr; // ZSTD_CCtx
    QByteArray m_buffer;
    qint64 m_raw = 0;
    bool m_failed = false;
};

// One file to embed, as write() lays them out.
struct PlannedBlob
{
    QString sourcePath; // absolute path of the bytes
    QString fileName;   // relative path inside the extraction dir
    quint64 size = 0;   // stat size at planning time
    MediaRole role = MediaRole::Source;
};

// Dafin: the layout shared by .drift and ZIP projects (ZipProject.h). Decides which entries are
// embedded — media that is gone degrades to a reference, a resource travels only with its embedded
// document — and the relative name each lands at on extraction, and fills `fileName` and `blob`
// (an index into the result) of every embedded entry. Entries resolving to one file share a blob.
QList<PlannedBlob> planLayout(QList<MediaEntry> &media);

// An image-sequence entry: no bytes of its own, its frames are its resources. Extraction remaps
// its path to the folder the frames land in.
bool isSequenceMedia(const MediaEntry &entry);

// Streams every embedded entry through a QSaveFile, so a cancel, a full disk or a crash cannot
// destroy the bundle being overwritten. Entries whose originalPath resolves to the same file share
// one blob.
bool write(const QString &path, const WriteRequest &request, const ProgressFn &progress,
           QString *error);

// Header + manifest only: cheap, and does not touch the blobs.
std::optional<BundleInfo> readManifest(const QString &path, QString *error);

// Unpacks every embedded blob into destDir, verifying each against the trailer as it lands, and
// fills pathRemap with originalPath -> extracted path for them. A blob already present at the
// right size is left alone, so reopening the same bundle is cheap.
bool extract(const QString &path, const QString &destDir, const ProgressFn &progress,
             QHash<QString, QString> *pathRemap, QString *error);

} // namespace drift::bundle
