#include "core/edit/TrackSettle.h"

#include "core/edit/TimelineOps.h"
#include "core/project/Project.h"

#include <QSet>

#include <algorithm>

namespace drift {

namespace {

bool overlaps(const Clip &a, const Clip &b)
{
    return a.timelineStart < b.timelineEnd() && b.timelineStart < a.timelineEnd();
}

bool overlapsAny(const QList<Clip> &clips, const QList<Clip> &group)
{
    for (const Clip &clip : clips) {
        for (const Clip &member : group) {
            if (overlaps(clip, member))
                return true;
        }
    }
    return false;
}

bool isPictureRow(const Track &track)
{
    return track.type == TrackType::Video || track.type == TrackType::Text || track.type == TrackType::Shape;
}

// Text < Shape < Video: the wider row's tools and file readers cover the narrower one's clips.
int width(TrackType type)
{
    return type == TrackType::Video ? 2 : type == TrackType::Shape ? 1 : 0;
}

// Rows the user set up by hand keep their clips and take no others.
bool isOrdinaryRow(const Track &track)
{
    return isPictureRow(track) && !track.locked && !track.hidden && track.name.isEmpty();
}

// An effect or mask on one of the row's lanes that belongs to no clip acts on whatever the row
// shows then, so a clip must neither leave it nor come under it. Pinned ones follow their clip.
bool underLooseLane(const QList<Track> &tracks, const Track &row, const QList<Clip> &group)
{
    for (const Track &lane : tracks) {
        if (!lane.isAdjustmentLane() || lane.parentTrackId != row.id)
            continue;
        for (const Clip &adjustment : lane.clips) {
            if (!adjustment.linkedClipId.isEmpty())
                continue;
            for (const Clip &member : group) {
                if (overlaps(adjustment, member))
                    return true;
            }
        }
    }
    return false;
}

// What has to move as one: `first` and every clip joined to it by a transition or an overlap.
QSet<QString> groupAround(const Track &track, const Clip &first)
{
    QSet<QString> ids{first.id};
    for (bool grew = true; grew;) {
        const qsizetype before = ids.size();
        for (const Transition &transition : track.transitions) {
            if (ids.contains(transition.fromClipId) || ids.contains(transition.toClipId)) {
                ids.insert(transition.fromClipId);
                ids.insert(transition.toClipId);
            }
        }
        for (const Clip &member : track.clips) {
            if (!ids.contains(member.id))
                continue;
            for (const Clip &other : track.clips) {
                if (overlaps(member, other))
                    ids.insert(other.id);
            }
        }
        grew = ids.size() != before;
    }
    return ids;
}

} // namespace

int settleFloatingClips(Project &project, int allowedEmptyRows)
{
    project.ensureTrackIds();
    // Shares its data with the project until a clip really moves.
    QList<Track> tracks = std::as_const(project).tracks();

    int floor = -1;
    int lastPicture = -1;
    for (int i = 0; i < tracks.size(); ++i) {
        const Track &track = tracks.at(i);
        if (track.isTransformLayer())
            return 0;
        if (track.type == TrackType::Video)
            floor = i;
        if (isPictureRow(track))
            lastPicture = i;
    }
    if (floor < 0)
        floor = lastPicture + 1;

    QSet<QString> movedIds;
    QSet<QString> emptied;
    // A clip only ever goes down, so this ends; a later round picks up what an earlier one freed.
    for (bool changed = true; changed;) {
        changed = false;
        for (int from = floor - 1; from >= 0; --from) {
            if (!isOrdinaryRow(tracks.at(from)))
                continue;
            for (int c = 0; c < tracks.at(from).clips.size();) {
                const QSet<QString> ids = groupAround(tracks.at(from), tracks.at(from).clips.at(c));
                QList<Clip> group;
                for (const Clip &clip : tracks.at(from).clips) {
                    if (ids.contains(clip.id))
                        group.append(clip);
                }

                int emptyRows = 0;
                int under = from + 1;
                for (; under < floor; ++under) {
                    const Track &row = tracks.at(under);
                    if (row.isAdjustmentLane() || row.isCameraLayer())
                        continue;
                    if (overlapsAny(row.clips, group))
                        break;
                    if (!emptied.contains(row.id))
                        ++emptyRows;
                }
                int to = -1;
                if (emptyRows > allowedEmptyRows && !underLooseLane(tracks, tracks.at(from), group)) {
                    const bool sound = std::any_of(group.cbegin(), group.cend(), [](const Clip &clip) {
                        return clip.type == ClipType::Video || clip.type == ClipType::Composite;
                    });
                    const Track &source = tracks.at(from);
                    for (int row = under - 1; row > from && to < 0; --row) {
                        const Track &target = tracks.at(row);
                        const bool sameSound = target.muted == source.muted && target.solo == source.solo
                                               && target.volume == source.volume && target.pan == source.pan;
                        if (isOrdinaryRow(target) && !emptied.contains(target.id) && (!sound || sameSound)
                            && !underLooseLane(tracks, target, group))
                            to = row;
                    }
                }
                if (to < 0) {
                    ++c;
                    continue;
                }

                Track &source = tracks[from];
                Track &target = tracks[to];
                source.clips.removeIf([&](const Clip &clip) { return ids.contains(clip.id); });
                target.clips.append(group);
                for (qsizetype t = source.transitions.size() - 1; t >= 0; --t) {
                    if (ids.contains(source.transitions.at(t).fromClipId))
                        target.transitions.append(source.transitions.takeAt(t));
                }
                for (const Clip &clip : std::as_const(group)) {
                    const TrackType needed = trackTypeForClipType(clip.type);
                    // A picture widens a graphic row too, which would hold it but has no masks.
                    if (width(needed) > width(target.type))
                        target.type = needed;
                }
                if (source.clips.isEmpty())
                    emptied.insert(source.id);
                movedIds.unite(ids);
                changed = true;
                // The clip now at `c` is the next one.
            }
        }
    }
    if (movedIds.isEmpty())
        return 0;

    project.tracks() = tracks;
    for (const QString &id : std::as_const(movedIds))
        moveLinkedAdjustmentsToHostTrack(project, id);
    for (qsizetype i = project.tracks().size() - 1; i >= 0; --i) {
        const Track &track = std::as_const(project).tracks().at(i);
        if (!emptied.contains(track.id))
            continue;
        const bool laneInUse = std::any_of(tracks.cbegin(), tracks.cend(), [&](const Track &lane) {
            return lane.isAdjustmentLane() && lane.parentTrackId == track.id
                   && std::any_of(lane.clips.cbegin(), lane.clips.cend(),
                                  [](const Clip &clip) { return clip.linkedClipId.isEmpty(); });
        });
        if (laneInUse)
            continue;
        const QString id = track.id;
        project.tracks().removeIf([&](const Track &row) {
            return row.id == id || (row.isAdjustmentLane() && row.parentTrackId == id);
        });
        i = qMin(i, project.tracks().size());
    }
    return int(movedIds.size());
}

} // namespace drift
