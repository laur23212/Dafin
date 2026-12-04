# Unreleased changes

Tracks work done on `main` **since the last public release**. Use this to see what is already fixed or added before filing an issue. Cleared when a new release ships.

**Last released version:** `0.9.1`

---

## ✅ Fixed

- Timeline: a file dragged in from the file manager (a picture, say) and let go above the top track, or between two tracks, now lands on the new track the ghost lane showed there and stays where you dropped it. It used to ignore that spot after the import and land on the first row that took its kind, which put it under the text tracks.
- Timeline: after trimming or moving clips, the trim pointer (and the "Drag to trim the end" tooltip) could stay stuck over every panel, and on Windows clicks and double-clicks elsewhere, Explorer included, needed extra clicks. The trim pointer now drops itself when no button is down and the pointer is away from the handle, or when Dafin loses focus, and Dafin hands back a mouse capture it still holds after the last button is released.
- AI Assist read only the first 12,000 characters of a long editing-knowledge file and never saw the rest; it now reads such a file page by page.

## ✨ Added

- Smooth slow motion: Properties › Speed › **Frame interpolation** (also in the speed strip's ▾ under *Slow motion*). **Optical Flow** builds the missing frames along the motion so a slowed 24 fps clip glides instead of stepping; **Frame Blending** mixes neighbouring frames and is lighter to play; **Frame Sampling** keeps the old look and stays the default. Where the motion can't be followed (cuts, very fast moves, blank areas) Optical Flow blends instead of guessing.
- Stickers: 131 flat vector stickers (106 designs; Black/White variants where made) in 16 new groups on the Stickers › Dafin tab: Warnings & Alerts, Speech Bubbles, Comic Emphasis, Celebrations, Ideas & Inspiration, Stars & Sparkles, Progress & Loading, Status Indicators, Interface Actions, Numbers, Social & Communication, Stamps, Food & Drink, Time, Education & Money, Travel & Weather. Added next to the textured set; nothing existing is replaced and the removed green line stickers are not restored.
- Learn my style: a new checkbox in Settings › Style, **Always run Personal Taste Engine, Context-Aware Learning in the background**. It is off by default, so learning stays off every time Dafin opens until you click the Learn my style button; tick it to have learning start by itself on every launch. Closing Dafin or opening another project now saves what was learned instead of losing it, and the category can be changed while learning.
- AI Assist knows more about editing: the built-in editing knowledge is now Taste Engine 0.9.3, with a production director for complete editable projects and motion reels, an acquisition director for finding specific footage, music and sound effects (real item pages and licence terms), and 22 reference notes. Your own knowledge folder and your learned style are untouched.
- AI Fill: a ✦ button on the timeline toolbar. Drag across the timeline to mark a space, describe what goes there (a title, lower third, arrow, counter…), and AI Assist puts an animation exactly there. The space can be resized or redrawn before generating, Change it / Try again add versions instead of replacing, ◀ ▶ switches between them (undoable, saved with the project), and the request can reach beyond the space ("…and arrows on the next clip"): the AI has every tool the chat has.
- Agent access: Copy for Codex, Connect to ChatGPT (web access through a tunnel, secret address, off by default), a Usage tab in the Agent log (calls, failures, repeats, time and reply sizes as Dafin measures them; the assistant's own tokens and price are not shown because they are not sent), and a model picker feeding copied Claude/Codex launch commands.
- Tutorial: a Tutorial button left of the Marketplace button opens a scrollable feature list; each feature has a summary and a guided tour that dims the screen, outlines the real button or panel and explains it step by step. Small ? buttons on the Assets, Properties, Preview and Timeline panels open their page. A welcome offers it once on first start.
- Text animations: **String Blur** and **String Blur (whole block)**, each with In and Out. The text starts blurred and transparent and sharpens into place together (Out reverses it); no letter-by-letter delay unless you raise Stagger.
- Effects: five adjustable **Wiggle** effects under Impact. **Creator Wiggle** is the quick jitter YouTubers use (jolts, tilt, zoom, motion blur, RGB split); **Sway**, **Tilt**, **Jelly** and **Quake Wiggle** shake differently. Every one has sliders for how much and how fast it wiggles, and an Edge fill slider so the frame edge never shows

## 🎨 Improved

- Timeline: a clip's edge trims as soon as you point at it, like Filmora: the trim cursor shows on any clip and dragging trims it, without selecting it first. Clips that touch share their boundary fairly (each end is as easy to grab as the next clip's start), the cursor no longer flickers while you hover an edge, and the top corner of a selected clip trims too. The fade dot now needs a deliberate grab: it only takes a press on the dot itself, grows when you point at it, and a click that does not move changes nothing.
- Timeline: with several clips selected, dragging a trim edge of one of them trims every selected clip by the same step on the same edge, with a live preview and one undo step. A clip that can't take the step stays as it was.
- Dragging titles, stickers, effects, media and other library items onto the timeline or preview: the drag lets go at once instead of hanging while the clip is made, and a drop does less work — the Properties panel rebuilds once instead of three times and only after the clip is on the timeline, a Scene Title's renderer is built by the preview on its own thread rather than during the drop, and the font list is filled when you first open it.
- Timeline: while you hold a clip with the mouse near the left or right edge of the timeline, or outside it, the timeline scrolls that way by itself (slowly at the edge, faster the further out you go) and can run past the end of the project, so a clip can be moved far without zooming out or dragging the scrollbar. It stops as soon as you let go.
- Text animation timing: Stagger, Duration/Period and "Readable within" can now be typed in milliseconds or seconds. A small ms / s button beside each field switches the unit (seconds show three decimals, so 1 ms precision either way).
