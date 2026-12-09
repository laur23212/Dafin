#pragma once

#include "core/project/SceneSun.h"
#include "core/project/BinFolder.h"
#include "core/project/media/MediaAsset.h"
#include "core/project/ProtectedRange.h"
#include "core/project/Transcript.h"
#include "core/project/Track.h"
#include "core/base/Time.h"

#include <QColor>
#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

#include <functional>
#include <initializer_list>

namespace drift {

struct Bookmark
{
    TimeUs timeUs = 0;
    QString label;
    // Dafin: marker colour as "#rrggbb"; empty draws the theme's marker colour.
    QString color;

    bool operator==(const Bookmark &) const = default;
};

// How the canvas area behind/around clips is filled.
enum class BackgroundKind { Color, Blur, Transparent };

struct Background
{
    BackgroundKind kind = BackgroundKind::Color;
    QColor color = Qt::black;    // used when kind == Color
    double blurStrength = 20.0;  // px blur radius; used when kind == Blur

    bool operator==(const Background &) const = default;
};

inline QString backgroundKindToString(BackgroundKind kind)
{
    switch (kind) {
    case BackgroundKind::Blur:
        return QStringLiteral("blur");
    case BackgroundKind::Transparent:
        return QStringLiteral("transparent");
    case BackgroundKind::Color:
    default:
        return QStringLiteral("color");
    }
}

inline BackgroundKind backgroundKindFromString(const QString &kind)
{
    if (kind == QLatin1String("blur"))
        return BackgroundKind::Blur;
    if (kind == QLatin1String("transparent"))
        return BackgroundKind::Transparent;
    return BackgroundKind::Color;
}

// Dafin: clip arrays Project::toJson() has already built, reused while one undo history is written.
// Undo states share the clip lists an edit did not touch (Project::shareUnchangedClipsWith), so
// writing 200 states of a 900-clip project serialised the same clips about 200 times. A list is
// recognised by its shared buffer, never by content. Only what the previous state used is kept,
// so memory stays at about two states' worth (writing a history one state at a time is what kept
// saving from needing gigabytes). Not thread-safe: one per write.
class ClipsJsonCache
{
public:
    // Before each state: forgets the lists the state before the previous one used.
    void nextState();
    // The array built for this very buffer, or null.
    const QJsonArray *find(const QList<Clip> &clips);
    void store(const QList<Clip> &clips, const QJsonArray &json);
    int size() const { return int(m_entries.size()); }

private:
    struct Entry
    {
        QList<Clip> keep; // holds the buffer, so its address cannot be reused meanwhile
        QJsonArray json;
        quint64 lastState = 0;
    };
    QHash<const Clip *, Entry> m_entries;
    quint64 m_state = 0;
};

// A track list that never shares its buffer with the list it was copied from.
//
// Project has value semantics on purpose: the undo stack and every edit path snapshot it by
// copy and then keep mutating the original — very often through a `Track &` or `Clip &` that
// was bound *before* the copy was taken. QList is copy-on-write, so a plain memberwise copy
// leaves both lists pointing at one buffer, and a write through such a reference bypasses
// QList's detach and lands in the snapshot as well as in the project. That silently broke undo
// for most clip edits: the "before" state was mutated into the "after" state, so undoing
// restored the value that had just been set.
//
// Detaching here, on the copy, is what fixes it: the copy gets its own buffers and the original
// keeps sole ownership of its, so references into the original stay valid *and* private. Two
// levels are needed and sufficient — the clip buffers are what those stale references point
// into, and everything below a Clip is reached through a detaching accessor at write time.
struct TrackList : QList<Track>
{
    using QList<Track>::QList;

    TrackList() = default;
    TrackList(const TrackList &other) : QList<Track>(other) { deepDetach(); }
    TrackList(const QList<Track> &other) : QList<Track>(other) { deepDetach(); }
    TrackList(TrackList &&) = default;

    TrackList &operator=(const TrackList &other)
    {
        QList<Track>::operator=(other);
        deepDetach();
        return *this;
    }
    TrackList &operator=(const QList<Track> &other)
    {
        QList<Track>::operator=(other);
        deepDetach();
        return *this;
    }
    TrackList &operator=(TrackList &&) = default;
    // Disambiguates `m_tracks = {...}`, which would otherwise match both the TrackList and the
    // QList overloads above. A fresh list shares nothing, so there is nothing to detach.
    TrackList &operator=(std::initializer_list<Track> items)
    {
        QList<Track>::operator=(items);
        return *this;
    }

    void deepDetach()
    {
        detach();
        for (Track &track : *this) {
            track.clips.detach();
            track.transitions.detach();
        }
    }
};

// Mints missing/duplicate track ids and repairs orphaned lanes; see Project::ensureTrackIds.
void ensureTrackIds(QList<Track> &tracks);

// A nested timeline played by Composite clips. Canvas size, fps and sample rate are the project's.
struct Sequence
{
    QString id;
    TrackList tracks;
};

// Dafin: a workspace, one of the project's separate main timelines (WorkspaceController). Media,
// composites and project settings are shared; each workspace has its own tracks, bookmarks, work
// area and view. The active workspace's values live in the Project's own fields, so its entry
// holds only its id and name (the rest is stale), as with an active Sequence.
struct TimelineWorkspace
{
    QString id;
    QString name;
    // > 0 for a "Render timeline N" made when an export was queued.
    int renderNumber = 0;
    TrackList tracks;
    QList<Bookmark> bookmarks;
    TimeUs workAreaInUs = -1;
    TimeUs workAreaOutUs = -1;
    TimeUs playheadUs = 0;
    // Timeline zoom and scroll as the timeline panel last showed them; zoom 0 = not known.
    double zoom = 0.0;
    double scrollX = 0.0;
    QStringList selectedClipIds;
    // Dafin: the editor layout (a workspace id of the editor's WorkspaceStore) this timeline is
    // edited in; empty = whatever is on screen. A view setting like zoom: not undoable, and
    // changing it does not mark the project as having unsaved changes.
    QString layoutId;
    // Dafin: a Motion Graphics session's own timeline (docs/motion-graphics-workspace.md). Never saved and
    // never listed: a save writes the project as if `returnTo` (the timeline it came from) were open.
    bool transient = false;
    QString returnTo;
};

// Dafin: how far apart a stereo render's two eyes stand, in project px: 64 mm at Dafin's 3D scale of
// 100 px per metre (the models' default; docs/pilot-keyframe-camera.md, "VR").
inline constexpr double kDefaultEyeDistancePx = 6.4;

// Root project document: tracks, assets, output settings.
class Project
{
public:
    static constexpr int kCurrentVersion = 24;

    Project() { resetToDefaultTimeline(); }

    QString name() const { return m_name; }
    void setName(const QString &name) { m_name = name; }

    // Stable across saves; names the extraction directory a packaged project unpacks into, so it
    // must survive a round-trip rather than being reminted per save.
    QString id() const { return m_id; }
    void setId(const QString &id) { m_id = id; }

    QString author() const { return m_author; }
    void setAuthor(const QString &author) { m_author = author; }

    QString description() const { return m_description; }
    void setDescription(const QString &description) { m_description = description; }

    // Dafin: source stretches agent cuts must keep, and the link to another edition of the same
    // material (see ProtectedRange.h). Both are undoable project state.
    const QList<ProtectedRange> &protectedRanges() const { return m_protectedRanges; }
    void setProtectedRanges(const QList<ProtectedRange> &ranges) { m_protectedRanges = ranges; }
    const VariantLink &variantLink() const { return m_variantLink; }
    void setVariantLink(const VariantLink &link) { m_variantLink = link; }

    QDateTime createdAt() const { return m_createdAt; }
    void setCreatedAt(const QDateTime &createdAt) { m_createdAt = createdAt; }

    QDateTime modifiedAt() const { return m_modifiedAt; }
    void setModifiedAt(const QDateTime &modifiedAt) { m_modifiedAt = modifiedAt; }

    int fps() const { return m_fps; }
    void setFps(int fps)
    {
        m_fps = qMax(1, fps);
        dropExactFrameRateIfStale();
    }
    // Dafin (C20): the exact rational rate beside the whole-number fps, for a project that came in
    // at 29.97 and the like. The editing grid stays on whole frames (fps()); only the rate frames
    // are exported at ("Same as project") follows this. Kept only while it still rounds to fps().
    void setExactFrameRate(int num, int den)
    {
        m_fpsNum = num;
        m_fpsDen = den;
        dropExactFrameRateIfStale();
    }
    bool hasExactFrameRate() const { return m_fpsNum > 0 && m_fpsDen > 1; }
    // The rate frames are exported at when the export dialog says "same as project".
    void frameRate(int *num, int *den) const
    {
        *num = hasExactFrameRate() ? m_fpsNum : m_fps;
        *den = hasExactFrameRate() ? m_fpsDen : 1;
    }

    int width() const { return m_width; }
    int height() const { return m_height; }
    int sampleRate() const { return m_sampleRate; }
    void setResolution(int width, int height) { m_width = width; m_height = height; }
    void setSampleRate(int rate) { m_sampleRate = rate; }

    // The tracks of the timeline open for editing: the main timeline, or the composite sequence
    // named by activeSequenceId(). Every edit path works on these, so opening a composite swaps
    // its tracks in here rather than teaching each of them about nesting.
    const QList<Track> &tracks() const { return m_tracks; }
    QList<Track> &tracks() { return m_tracks; }

    // Empty = the main timeline.
    QString activeSequenceId() const { return m_activeSequenceId; }
    // Stores the open tracks back into their slot and loads `id`'s. False for an unknown id.
    bool activateSequence(const QString &id);
    bool hasSequence(const QString &id) const { return id.isEmpty() || m_sequences.contains(id); }
    // Tracks of any timeline, wherever they currently live. Empty id = the main timeline.
    const QList<Track> &sequenceTracks(const QString &id) const;
    const QList<Track> &rootTracks() const { return sequenceTracks({}); }
    TimeUs sequenceDurationUs(const QString &id) const;
    QStringList sequenceIds() const { return m_sequences.keys(); }
    // A copy with `id` active, for rendering that timeline through code that reads tracks().
    Project sequenceView(const QString &id) const;
    QString addSequence(TrackList tracks);
    // Must not be the active sequence.
    void removeSequence(const QString &id);
    // Dafin: replaces a composite's tracks (the open tracks when it is the open one). False for the
    // main timeline or an unknown id.
    bool replaceSequenceTracks(const QString &id, const QList<Track> &tracks);

    // Every timeline's tracks — the open one, the main one and each composite's — for passes that
    // must reach clips wherever they live (path remaps, packaging).
    template <typename Fn>
    void forEachTrackList(Fn &&fn)
    {
        fn(static_cast<QList<Track> &>(m_tracks));
        if (!m_activeSequenceId.isEmpty())
            fn(static_cast<QList<Track> &>(m_rootTracks));
        for (auto it = m_sequences.begin(); it != m_sequences.end(); ++it) {
            if (it.key() != m_activeSequenceId)
                fn(static_cast<QList<Track> &>(it->tracks));
        }
        // Dafin: the other workspaces' timelines.
        for (TimelineWorkspace &workspace : m_workspaces) {
            if (workspace.id != m_activeWorkspaceId)
                fn(static_cast<QList<Track> &>(workspace.tracks));
        }
    }
    template <typename Fn>
    void forEachTrackList(Fn &&fn) const
    {
        fn(tracks());
        if (!m_activeSequenceId.isEmpty())
            fn(rootTracks());
        for (const QString &id : m_sequences.keys()) {
            if (id != m_activeSequenceId)
                fn(sequenceTracks(id));
        }
        for (const TimelineWorkspace &workspace : m_workspaces) {
            if (workspace.id != m_activeWorkspaceId)
                fn(static_cast<const QList<Track> &>(workspace.tracks));
        }
    }

    // Dafin workspaces (ProjectWorkspaces.cpp). Empty list = the one implicit workspace of a
    // project that never had a second one. Not undoable: ProjectSnapshotCommand keeps the live
    // set across undo/redo (keepWorkspacesFrom), and the undo history's states leave it out.
    const QList<TimelineWorkspace> &workspaces() const { return m_workspaces; }
    QString activeWorkspaceId() const { return m_activeWorkspaceId; }
    int workspaceIndex(const QString &id) const;
    // Gives the open timeline an entry, named `name`, when there is none yet.
    void ensureWorkspaces(const QString &name);
    // Mints an id when it is empty; returns it. Needs ensureWorkspaces first.
    QString addWorkspace(TimelineWorkspace workspace);
    // Not the active one. False when refused.
    bool removeWorkspace(const QString &id);
    bool renameWorkspace(const QString &id, const QString &name);
    // Stores the open main timeline into the active entry and loads `id`'s. Refused (false) while
    // a composite is open or for an unknown id. View fields (playhead…) are the caller's to fill.
    bool activateWorkspace(const QString &id);
    // Dafin: the project without its transient workspaces (Motion Graphics sessions), with the timeline a
    // transient one came from open again. What toJson writes when any is present.
    Project withoutTransientWorkspaces() const;
    // The active entry, to record its view before switching away; null when there is none.
    TimelineWorkspace *activeWorkspace();
    // Dafin: the editor layout a timeline is edited in (TimelineWorkspace::layoutId). Empty for an
    // unknown id; false when the id is unknown or the layout is already that.
    QString workspaceLayout(const QString &id) const;
    bool setWorkspaceLayout(const QString &id, const QString &layoutId);
    // How many render timelines have been made, for the next one's number.
    int renderTimelineCount() const { return m_renderTimelineCount; }
    void setRenderTimelineCount(int count) { m_renderTimelineCount = qMax(0, count); }
    // After an undo/redo put an older state in: the live workspaces come back, and so does any
    // media or composite another workspace still uses that the older state had not got yet.
    void keepWorkspacesFrom(const Project &live);

    // Composite tabs the user has open, in tab order. Saved with the project.
    const QStringList &openSequenceTabs() const { return m_openSequenceTabs; }
    QStringList &openSequenceTabs() { return m_openSequenceTabs; }

    const QList<QString> &assetOrder() const { return m_assetOrder; }
    QList<QString> &assetOrder() { return m_assetOrder; }
    const QHash<QString, MediaAsset> &assets() const { return m_assetsById; }
    QHash<QString, MediaAsset> &assets() { return m_assetsById; }

    const QList<QString> &binFolderOrder() const { return m_binFolderOrder; }
    QList<QString> &binFolderOrder() { return m_binFolderOrder; }
    const QHash<QString, BinFolder> &binFolders() const { return m_binFoldersById; }
    QHash<QString, BinFolder> &binFolders() { return m_binFoldersById; }

    const QList<Bookmark> &bookmarks() const { return m_bookmarks; }
    QList<Bookmark> &bookmarks() { return m_bookmarks; }

    // Timeline work area (Mark In / Mark Out). Unset markers use -1.
    TimeUs workAreaInUs() const { return m_workAreaInUs; }
    TimeUs workAreaOutUs() const { return m_workAreaOutUs; }
    void setWorkAreaInUs(TimeUs us) { m_workAreaInUs = us; }
    void setWorkAreaOutUs(TimeUs us) { m_workAreaOutUs = us; }
    void clearWorkArea()
    {
        m_workAreaInUs = -1;
        m_workAreaOutUs = -1;
    }
    bool hasWorkArea() const { return m_workAreaInUs >= 0 && m_workAreaOutUs > m_workAreaInUs; }

    const Background &background() const { return m_background; }
    void setBackground(const Background &background) { m_background = background; }
    // Dafin: the sun the 3D models cast shadows from (SceneSun.h). Off by default.
    const SceneSun &sun() const { return m_sun; }
    void setSun(const SceneSun &sun) { m_sun = sun; }
    // Dafin: a 360° / 180° project (docs/pilot-keyframe-camera.md, "360° output"): 0 is an ordinary
    // flat video; 1 exports every frame as a 360° equirectangular panorama round the scene camera's
    // eye (the project should be 2:1), 2 as a 180° one (1:1). Titles and other clips are cards in
    // the world, so they come out undistorted in a 360° player. The preview still shows the
    // camera's view (a 360° player) unless asked for the flat panorama. Saved only when set.
    int panorama() const { return m_panorama; }
    void setPanorama(int mode) { m_panorama = mode == 1 || mode == 2 ? mode : 0; }
    // Dafin: a VR (stereo) panorama: 0 mono, 1 top-bottom (left eye on top), 2 side-by-side (left
    // eye on the left), SkyFormat's numbers. Each eye is rendered from its own position, eyeDistance
    // px apart (6.4 px: 64 mm at Dafin's 100 px per metre), so titles have real depth. Only with
    // panorama() set. Saved only when set.
    int panoramaStereo() const { return m_panorama != 0 ? m_panoramaStereo : 0; }
    void setPanoramaStereo(int stereo) { m_panoramaStereo = stereo == 1 || stereo == 2 ? stereo : 0; }
    double eyeDistance() const { return m_eyeDistance; }
    void setEyeDistance(double px) { m_eyeDistance = px > 0.0 && px < 1000.0 ? px : kDefaultEyeDistancePx; }

    void resetToDefaultTimeline();
    TimeUs durationUs() const;

    // Mints an id for every track that lacks one, and drops a nested adjustment lane's
    // `parentTrackId` when the track it names is gone. Track creation is spread over a dozen
    // call sites (plus tests, which build bare `Track{.type = …}` aggregates), so minting is
    // centralised here rather than duplicated: anything that appends a track can leave the id
    // empty and this makes it valid. Idempotent — existing ids are never rewritten.
    void ensureTrackIds();

    int trackIndexById(const QString &id) const;

    // Copy that uniquely owns its Qt containers. A plain `Project copy = *this` shares
    // QMap/QList payloads via implicit sharing; mutating either side while another thread
    // reads the other is a use-after-free. Call this before handing a snapshot to a worker.
    Project detachedCopy() const;
    // Dafin: detachedCopy() for a snapshot that replaces `previous`, another snapshot no thread
    // writes to. A track whose clips equal the same track's (by id) in `previous` takes
    // `previous`'s clip buffer instead of a deep copy, so an edit to one clip of a 900-clip project
    // copies one track, and the preview's live, compositor and audio snapshots hold one copy of
    // what did not change. Never pass the live project as `previous`: the result must share
    // nothing with a project that is written to.
    Project detachedCopyReusing(const Project &previous) const;
    // Dafin: for undo history only. Points every track's clip list that is equal in content to the
    // same track's (by id) in `other` at `other`'s buffer, so two snapshots hold one copy of what
    // an edit did not touch. Each snapshot used to own a full copy of every clip: 200 undo steps
    // of a 900-clip project held over 1 GB. Never call it on the live project: TrackList keeps
    // that one unshared on purpose (stale references), and undo still copies snapshots into it.
    void shareUnchangedClipsWith(const Project &other);

    QString addAsset(MediaAsset asset);
    MediaAsset *asset(const QString &id);
    const MediaAsset *asset(const QString &id) const;
    int assetIndex(const QString &id) const;
    QString assetIdAt(int index) const;

    // Word-level transcripts keyed by asset id. Not undoable: a transcript can cost money to make,
    // so ProjectSnapshotCommand carries the live set across undo/redo, and entries outlive their
    // asset so undoing a removal brings the transcript back with it.
    TranscriptPtr transcript(const QString &assetId) const { return m_transcripts.value(assetId); }
    void setTranscript(const QString &assetId, TranscriptPtr transcript);
    const QHash<QString, TranscriptPtr> &transcripts() const { return m_transcripts; }
    void setTranscripts(const QHash<QString, TranscriptPtr> &transcripts) { m_transcripts = transcripts; }

    QString addBinFolder(BinFolder folder);
    BinFolder *binFolder(const QString &id);
    const BinFolder *binFolder(const QString &id) const;
    int binFolderIndex(const QString &id) const;
    QString binFolderIdAt(int index) const;

    static Project fromJson(const QJsonObject &object, QString *errorOut = nullptr);
    QJsonObject toJson(bool includeTranscripts = true) const;
    // Dafin: the same, taking clip arrays from `clipsCache` (and adding to it) when given.
    QJsonObject toJson(bool includeTranscripts, ClipsJsonCache *clipsCache) const;
    // Compact JSON of toJson(false); SHA-256 hex of those bytes. Undo history and on-disk
    // history snapshots share this so a file named <hash>.json hashes back to <hash>.
    // Transcripts are left out: they are not undoable state, and hashing hundreds of KB of
    // words on every edit would be wasted work.
    QByteArray toCompactJson() const;
    QString contentHash() const;

private:
    void dropExactFrameRateIfStale()
    {
        if (m_fpsNum > 0 && m_fpsDen > 1) {
            const double rate = double(m_fpsNum) / double(m_fpsDen);
            if (static_cast<int>(rate + 0.5) == m_fps)
                return;
        }
        m_fpsNum = 0;
        m_fpsDen = 0;
    }

    QString m_name = QStringLiteral("Untitled Project");
    QString m_id;
    QString m_author;
    QString m_description;
    QList<ProtectedRange> m_protectedRanges;
    VariantLink m_variantLink;
    QDateTime m_createdAt;
    QDateTime m_modifiedAt;
    int m_fps = 30;
    int m_fpsNum = 0; // exact rate as num/den when fps is its rounding (29.97 -> 30000/1001); 0 = none
    int m_fpsDen = 0;
    int m_width = 1920;
    int m_height = 1080;
    int m_sampleRate = 48000;
    TrackList m_tracks;
    // Main timeline's tracks while a composite is active; stale otherwise (m_tracks holds them).
    TrackList m_rootTracks;
    // A sequence's entry is stale while it is the active one.
    QHash<QString, Sequence> m_sequences;
    QString m_activeSequenceId;
    QStringList m_openSequenceTabs;
    QList<Bookmark> m_bookmarks;
    TimeUs m_workAreaInUs = -1;
    TimeUs m_workAreaOutUs = -1;
    Background m_background;
    SceneSun m_sun;
    int m_panorama = 0;
    int m_panoramaStereo = 0;
    double m_eyeDistance = kDefaultEyeDistancePx;
    QList<QString> m_assetOrder;
    QHash<QString, MediaAsset> m_assetsById;
    QList<QString> m_binFolderOrder;
    QHash<QString, BinFolder> m_binFoldersById;
    QHash<QString, TranscriptPtr> m_transcripts;
    // Dafin workspaces.
    QList<TimelineWorkspace> m_workspaces;
    QString m_activeWorkspaceId;
    int m_renderTimelineCount = 0;

    // ProjectWorkspaces.cpp: reads/writes the "workspaces" block with Project.cpp's track codec.
    friend void workspacesFromJson(Project &project, const QJsonObject &object,
                                   const std::function<TrackList(const QJsonArray &)> &tracksFromJson);
    friend void workspacesToJson(const Project &project, QJsonObject &root,
                                 const std::function<QJsonArray(const QList<Track> &)> &tracksToJson);
};

void workspacesFromJson(Project &project, const QJsonObject &object,
                        const std::function<TrackList(const QJsonArray &)> &tracksFromJson);
void workspacesToJson(const Project &project, QJsonObject &root,
                      const std::function<QJsonArray(const QList<Track> &)> &tracksToJson);

} // namespace drift
