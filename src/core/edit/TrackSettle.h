#pragma once

namespace drift {

class Project;

// Dafin "Keep tracks packed together": brings the titles, stickers, pictures and videos above the
// main video down to what they stand on. A clip with more than `allowedEmptyRows` rows between it
// and the first clip under it (during its own time) moves to the row right above that clip; rows
// left without a clip go. Returns how many clips moved.
//
// The picture never changes: a clip only passes rows where nothing plays during its time, so no
// two clips that are on screen together swap places. Rows hold different kinds of clips after it
// (a title beside a picture, as in Filmora); a row's type becomes the widest one its clips need.
//
// Left alone: the lowest video row and all below it, locked, hidden, named and subtitle rows, a
// clip under a loose effect or mask lane, and any timeline with a transform layer (its span is
// counted in rows).
int settleFloatingClips(Project &project, int allowedEmptyRows);

} // namespace drift
