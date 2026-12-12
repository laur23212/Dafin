# Local AI chat

Dafin ships without an AI model. You download one when you want it, like any Extra. It runs
**on your computer**: nothing is uploaded, and you need no account and no API key.

## Where to get one

- **AI tab › Local AI chat**
- **Extras**: the banner on Discover, the *Local AI chat: pick one model* shelf, or the AI Assistant section
- The **Local AI** window opens by itself when you use AI Fill or the search-bar chat with no AI set up

One model is enough. Installing it also installs the engine that runs it (llama.cpp). If your
graphics card can hold the model, Dafin installs the faster graphics-card engine instead.

| Model | Download | Runs well with | Good for |
|---|---|---|---|
| Qwen3.5 0.8B | ~0.8 GB | 6 GB RAM | Simple commands |
| Qwen3.5 2B | ~1.3 GB | 8 GB RAM | A basic editing assistant |
| **Qwen3.5 4B** | ~2.7 GB | 12 GB RAM, or a 4 GB graphics card | Editing assistant and planning (the usual pick) |
| Qwen3.5 9B | ~5.7 GB | 16 GB RAM, or an 8 GB graphics card | More complex editing decisions |
| Qwen3.8 27B | ~17.8 GB | 32 GB RAM, or a 24 GB graphics card | Advanced reasoning and planning |
| Qwen4 35B-A3B | ~22 GB | 48 GB RAM | High-end workstations (newest, December 2026) |

Each card shows a verdict for **this** PC: **Runs well**, **Will be slow** (answers can take a
minute) or **Too big for this PC**. Dafin works it out from your RAM and your graphics card's own
memory. It asks before you install a model that is too big.

## Install a model on another drive

Pressing **Install** on a model (in the AI tab, the Local AI window or Extras) first asks **Where
should Qwen be installed?** The coloured button, **Install in the Dafin folder**, uses Dafin's own
folder. **Choose where to install…** opens the folder picker so you can pick another drive. The folder
you pick is remembered for the next model. Dafin runs the model from wherever it was installed.

Under **Install models in** in the Local AI panel, press **Choose folder…** and pick any folder, such
as one on a second SSD. New models are installed in `<folder>/Dafin AI models/<model>`, and the
download itself happens there too, so the drive Dafin is installed on is not used for it. The panel
shows how much space is free in the folder and warns before a model that will not fit. **Use Dafin's
own folder** switches back.

- Models you already installed stay where they are; to move one, **Remove** it and install it again.
- **Remove** deletes a model from wherever it is.
- If the drive is not connected when Dafin starts, the model is not offered until it is back; Dafin keeps its record, so it works again once the drive returns.
- The small engine (llama.cpp) always stays in Dafin's own folder.

## Good to know

- **The smarter the model, the stronger the computer it needs.** A big model on a low-spec PC may not start at all, or may take minutes for each answer.
- **The computer can feel slower while the AI answers.** The AI runs on your own processor or graphics card and uses several GB of memory. Dafin starts it when you first use it, stops it after 10 minutes without use, and stops it when Dafin closes.
- **The first answer takes the longest** (about 10–60 seconds while the model loads). Later answers are quicker.
- **Small models make mistakes.** You can undo every edit with Ctrl+Z. Check the result.
- **It can't make real video footage.** Asking AI Fill for "a video segment here" gives you an animated design, such as a title, a slide or a motion graphic.
- Local AI is off in compatibility (low-spec) mode.
- The models are made by the Qwen team (Apache-2.0) and the engine by llama.cpp (MIT). Every download is checked against the SHA-256 that Hugging Face or GitHub publishes for it, and a file without one is not installed.

## Model updates

New models come out often. Dafin keeps a short list of models that have been tried in Dafin
(`resources/localai/models.json`, read from GitHub, so a new model reaches you without a new Dafin
release). When the list has a newer model in the **same size class** as yours that runs on your
PC, Dafin offers it:

- a pop-up with **Update…**, and a row in the bell that stays until you update or press **Skip this version** (**Not now** hides it until the next start);
- the old model stays in use until the new one has started once; then Dafin offers to **remove the old one** to free the space;
- if the new model fails to start, Dafin keeps using the old one and says so.

In the Local AI panel, **Check for updates** can be set to *When Dafin starts* (at most once a day;
the default), *Once a week* or *Never*, and **Check now** checks right away. **Ask before downloading
an update** is on by default. If you turn it off, Dafin downloads an update that runs well on your
PC by itself. A newer engine listed with it is installed together with the model. A low-spec PC is
never offered a model that is too big for it.

The list can only name Hugging Face repositories. Dafin builds the download address itself and
checks every file against its published SHA-256.

## Where you can use it

- **The search box**: it takes turns saying *Search* and *Chat with AI*. A sentence or a question goes to the AI, which can also edit your project. Click away to hide the chat, and click the box again to bring it back.
- **AI Fill**: mark a space on the timeline, then describe what goes there. You can also **Mark area** or **Pick in video** on the preview, for example to pick a face and ask "blur this face".
- **Settings › AI & Cloud › AI service for chat and AI Fill**: the service called *On this computer*.
- **Text-based editing**: the **Ask AI** box, for example "cut the part about lunch".

## The Taste Engine with local models

Inside Dafin, Qwen uses the same built-in editing knowledge (the Taste Engine) as Claude or
ChatGPT. Small models (0.8B, 2B), and any model on a PC with less than 7 GB of RAM, get a short form
of it, so their limited room is left for your request. They can still open the full files when a
task needs them. The Qwen Chat page in the browser doesn't use the Taste Engine.

## Qwen Chat (outside Dafin)

You can chat with Qwen separately from Dafin on a ChatGPT-style page in your browser. **You can't
edit in Dafin from there**, but you can ask Qwen anything. To open it, use **Open Qwen Chat** in the
Local AI panel, or the **Qwen Chat** shortcut on your desktop and in the app menu. The shortcut is
added when you install a model, and you can untick it in the panel. The shortcut opens a small
window that runs Qwen and the page, without the editor. It uses the model you already installed,
so nothing more is downloaded.

## Using your own Ollama or LM Studio

Under **Advanced: use my own local AI**, **Find local AI servers** lists the models that Ollama
(`127.0.0.1:11434`) or LM Studio (`127.0.0.1:1234`) have. **Use it** points AI Assist at that model.
Pick one that supports tools (Ollama marks these "tools"). Other models can chat but can't edit
your project.
