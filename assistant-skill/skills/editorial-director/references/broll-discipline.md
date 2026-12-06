# B-roll, covers and inserts: how much, and how to keep it honest

**Provenance:** adapted for Dafin from the B-roll rules of Ghost Editor (kurbaitaev, MIT), which came from its author's audit of 29 talking-head reels. The numbers are starting values from that audit, not Dafin-verified rules, and a different channel can need other numbers. The user's request and Dafin's tool results outrank this file.

The audit's main finding: weak edits did not animate worse, they showed too much of the wrong footage, too often.

## Rules

1. **Few inserts, each on its line.** For a talking head, start from at most about 3 inserts a minute. Every shot has to show what the line under it says. When nothing shows the line, leave the speaker or a plain text card on screen rather than reach for a loose shot. Never invent events or swap in unrelated footage.
2. **Stills before cutaways.** One still image in a frame, a card or a collage page carries an idea with less churn than three clips.
3. **Keep the speaker on screen.** In the audit, good reels kept the speaker visible about three quarters of the time and weak ones about half. Use it as a warning sign: if full-screen inserts take over, reduce them.
4. **Never regrade the speaker's face.** Leave the speaker's footage in its as-shot colour unless the user asks for a look. Conform inserts to the speaker (match warmth and saturation), not the other way round. Cold, desaturated stock next to a warm plate is the most common tell.
5. **People in B-roll.** If the channel has rules about who or what may appear in B-roll or stock (for example no children, no alcohol, no national symbols), ask the user once and write them down. Never invent such rules. Check each insert against them from `frames`, and send frames only to the AI service the user agreed to.
6. **Stay inside the project.** Use footage from the user's own library first (`list_assets`), then Dafin's stock sources (see acquisition-director). Check the licence of whatever you add. Do not take clips from videos on the web.

## Covering a real look-away

First decide whether it needs a cover. Blinks, glances under about half a second and small head movements stay on screen. For a real look-away use the cheapest fix that works, in this order:

1. trim or cut it out, at a pause or a sentence edge (a split edit helps when the eyes drop at the end of a line);
2. punch in to a tighter crop, or to the hands, so the cut reads as rhythm;
3. hold the graphic already on screen until the eyes return;
4. a framed or split insert that keeps the edit's own layout;
5. a full-screen shot, last.

One audited reel hid 31 flagged windows behind inserts, 29 of them blips under half a second, and ended with the speaker on screen a third of the time.

## Check before reporting

- Does every insert answer its line? Count them per minute.
- Does the speaker stay on screen most of the time?
- Do inserts match the speaker's colour? Look at `frames` side by side.
- Protected ranges untouched (`list_protected_ranges`).
- Say what was added, what was left bare on purpose, and how to undo.
