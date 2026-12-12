#pragma once

#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

namespace drift {
class Project;
}

// Dafin: every media path or URI a project refers to, and where in it the reference sits. Read
// only: nothing here opens a file, stats one or changes the project it is given. Callers read
// saved documents themselves and pass the bytes in.
//
// The answer is either complete or explicitly incomplete. A document that cannot be parsed, one
// that is too large or too deep, or a list that hits the reference limit makes the whole
// collection incomplete, and code that deletes files must then delete nothing (decideKeep).

namespace drift::refs {

// Where the reference was found. Current is the open timeline of the live project and its media
// bin; Workspace and Sequence are its other timelines; the rest are other copies of the project.
enum class Place { Current, Workspace, Sequence, History, PendingSave, SavedProject, Backup, Recovery };

// What the file is to the project. Source, Model and Template must be found again by hand when
// missing; Derived files (mattes, face tracks, depth maps, stabilized renders) can be re-made by
// re-running the tool that made them; Cache files (thumbnails, filmstrips) are rebuilt on load.
enum class Kind { Source, Model, Template, Derived, Cache };

QString placeName(Place place);
QString kindName(Kind kind);

struct Reference
{
    QString path;  // as written in the project: a file path or a URI
    Place place = Place::Current;
    QString where; // workspace name, sequence id, document path, ...
    Kind kind = Kind::Source;
};

struct Limits
{
    int maxReferences = 200000;
    int maxDepth = 64;                         // JSON nesting
    qint64 maxDocumentBytes = 512LL * 1024 * 1024;
};

struct Collection
{
    bool complete = true;
    QString incompleteReason;
    QList<Reference> references;

    void markIncomplete(const QString &reason);
    // Appends `other`; incomplete if either is.
    void merge(const Collection &other);
    // Whether any reference names `path` (separators, "file:" URIs and, on Windows, letter case
    // are normalised).
    bool mentions(const QString &path) const;
};

// The comparison key mentions() and decideKeep() use. Empty for an empty or non-file URI.
QString normalizedPath(const QString &path);

// A live project or its detached copy. With `place` Current, each reference is tagged by the
// timeline it lives on (Current, Workspace, Sequence); with any other place, every reference gets
// that place and `where` names the timeline after `label`.
Collection collectProject(const Project &project, Place place = Place::Current,
                          const QString &label = QString(), const Limits &limits = {});

// A project document already in memory (a recovery snapshot's JSON text, a saved bundle's
// document, a history snapshot). Every path-shaped string counts, wherever it sits: erring wide
// only ever keeps a file. Unparsable, too large or too deep → incomplete.
Collection collectDocument(const QByteArray &json, Place place, const QString &label,
                           const Limits &limits = {});
Collection collectDocument(const QJsonObject &document, Place place, const QString &label,
                           const Limits &limits = {});

// The media list a bundle manifest records (originalPath of each entry, roles mapped to kinds).
struct ManifestEntry
{
    QString path;
    QString resourceOf;
    bool derived = false; // matte, face track, depth, stabilized render
    bool model = false;
};
Collection collectManifest(const QList<ManifestEntry> &media, Place place, const QString &label,
                           const Limits &limits = {});

// Which of `candidates` (files a cleanup is about to delete) must stay. When `references` is
// incomplete every candidate stays. Otherwise a candidate stays when a reference names it, or when
// it sits under the folder of a referenced Lottie/SVG document or image sequence (or of a
// .gltf/.obj/.fbx model that has a folder of its own), since those load files from beside
// themselves. `why` says, per kept candidate, what keeps it.
struct KeepDecision
{
    bool complete = false;
    QString reason;          // why nothing could be decided, when !complete
    QSet<QString> keep;      // candidates as given
    QHash<QString, QString> why;
};
KeepDecision decideKeep(const QStringList &candidates, const Collection &references);

} // namespace drift::refs
