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
No media, file names or paths are kept, and nothing leaves the computer unless the user connects Google Drive (below), which copies the style folder into their own Drive.

## Where it lives
`<style folder>/profiles/<category>.json` and `<style folder>/sessions/<category>/<time>.json`. The folder is
chosen in Settings › Style (default `Documents/Dafin Style`), outside Dafin's own data, so it survives a reinstall
or a new computer; inside Google Drive, OneDrive or Dropbox it follows the user between computers (or use the built-in Google Drive sync below). When Dafin finds
profiles in the folder it uses them. *Delete everything learned* removes only `profiles/` and `sessions/`.

## Google Drive sync (Settings › Style › Google Drive)
For a user with more than one computer: the learned style follows them. Edit on one laptop with *Learn my style* on and
Dafin saves the session as always, then uploads it; the other laptop downloads it and its own profile now includes it.
Both ways, with no exporting or copying of files.

- **Connect:** *Connect Google Drive* opens the browser; the user allows access once. Dafin asks for the `drive.file`
  permission only, so it can see the `Dafin_my_style` folder it creates and nothing else in the Drive. *Disconnect*
  takes the permission back at Google and deletes the token here; files in Drive and on disk stay.
- **Google app:** Google requires an app of its own. In Settings the user pastes the Client ID and secret of a Google
  Cloud *Desktop app* OAuth client (the page lists the steps). The app has to be set to *In production*: in *Testing*,
  Google ends the sign-in every 7 days and Dafin then asks to connect again. A Dafin build can carry a client of its
  own (`-DDAFIN_GOOGLE_CLIENT_ID=... -DDAFIN_GOOGLE_CLIENT_SECRET=...`), and the fields are then hidden.
- **In Drive:** `Dafin_my_style/profiles/<category>.json` (a readable copy, rewritten when it changed) and
  `Dafin_my_style/sessions/<category>/<session>.json` (one file per learned session, never changed).
- **How it merges:** the sessions are what travels. Each has a name no other session has, so Dafin compares names:
  sessions Drive lacks are uploaded, sessions this computer lacks are downloaded. A downloaded session is folded into
  the local profile exactly once (only when its file is new here), so nothing is counted twice and two computers never
  overwrite each other's profile. Categories stay separate.
- **When:** a few seconds after a session is saved or a style is imported, when Dafin opens, every ten minutes while it
  is open, and on *Sync now*. *Sync automatically* off leaves only *Sync now*. A computer that is offline catches up at
  its next sync. A session saved as Dafin closes is uploaded the next time Dafin opens.
- **Never deleted:** a sync never deletes anything, in Drive or on disk. *Delete everything learned* only empties the
  style folder here, so while connected the next sync brings the Drive copy back (the page says so). To remove the style
  from Drive, delete the `Dafin_my_style` folder in Drive.
- **Privacy:** only what is already in the style folder (action names, counts, timeline numbers; no media, names or
  paths) goes to the user's own Drive. The sign-in token and the client secret are kept in the credential store, not in
  the settings file.
- **Not synced:** a profile imported from a file *without* sessions has nothing to send (only sessions travel); the
  style folder's location (each computer chooses its own); the category and the switches.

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
