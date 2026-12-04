# Learning mode (Learn my style)

Teaches Dafin, and any AI the user connects, how the user edits. Off by default: off on every launch until the user
switches it on, unless they tick *Always run in the background* (below).

## Using it
- **Start/stop:** the *Learn my style* button on the timeline toolbar (lit while learning), or Settings › Style.
  Either one only lasts until Dafin closes.
- **Always run in the background:** Settings › Style › *Always run Personal Taste Engine, Context-Aware Learning in
  the background* (a checkbox, off by default, kept in `style/alwaysLearn`). Ticked, learning starts by itself every
  time Dafin opens, and ticking it starts learning at once. Each project gets its own session: opening another project
  saves the one before (read from that project, before it is replaced) and starts a new one once the new project has
  loaded. The toolbar button still stops learning until Dafin is opened again; unticking stops it now (and saves).
- **Category first:** a tutorial is not a wedding or an AMV. Pick the category in Settings › Style (built in:
  tutorial, wedding, event, amv, music-video, documentary, cinematic, commercial, shorts, gaming, podcast, vlog,
  youtube-explainer, general; or type your own). Each category has its own profile and they are never mixed.
  Changing the category while learning saves what was learned so far under the old category and carries on in the
  new one, so categories are still never mixed.
- **This is good:** while learning, Settings › Style has a button that flags a moment the user likes.
- **Stopping saves:** the session summary is written to the style folder and folded into the category's profile.
  Closing Dafin while learning saves the session too. A session closed by Dafin itself (closing, opening another
  project, changing category) is only saved when something was edited or marked, so background learning does not
  fill the profile with empty sessions; the button and the switch always save. A crash still loses the open session.
  An undo stack the editor clears (Collect media, a workspace switch) is no longer counted as an undo.

## What is recorded
Only while it is on: the labels of the user's edits (the undo-history text with names, paths and numbers removed),
how many edits and undos, flagged moments (playhead, last action), and, when it is switched off, numbers read from
the finished timeline: shot length (average, median, shortest and longest tenth), cuts, transitions and titles per
minute, effects per shot, shares of reversed, speed-changed and faded clips, audio tracks and video layers used.
No media, file names or paths are kept, and nothing leaves the computer.

## Where it lives
`<style folder>/profiles/<category>.json` and `<style folder>/sessions/<category>/<time>.json`. The folder is
chosen in Settings › Style (default `Documents/Dafin Style`), outside Dafin's own data, so it survives a reinstall
or a new computer; inside Google Drive, OneDrive or Dropbox it follows the user between computers. When Dafin finds
profiles in the folder it uses them. *Delete everything learned* removes only `profiles/` and `sessions/`.

## Export and import (Settings › Style)
- **Export all / this category:** one `.dafinstyle` file (JSON, `{format:"dafin-style", version:1, categories}`),
  with or without the session summaries.
- **As text for an AI:** a readable Markdown summary of one category to paste into any chat.
- **Import:** the user chooses *Merge into my style* (sessions are combined, weighted by session count) or *Replace
  what I have*. A file from a newer Dafin, or one that is not a style file, is refused.

## For AIs
Over MCP: `style_list`, `style_read` (see `docs/MCP.md`), and `skill_list` / `skill_read` for the Taste Engine files.
The AI cannot start or stop learning.

## Not in this version
Suggesting a category automatically from the footage, learning from audio or picture content, and learning from the
edits of an AI. Sessions are summarized from the undo history, so a very long edit with an undo history that was
cleared gives a thin action list (the timeline numbers are still read).
