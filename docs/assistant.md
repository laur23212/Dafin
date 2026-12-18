# AI Assist (Dafin)

A chat window inside the editor: type what you want ("cut the pauses longer than a second", "add
bold captions"), and a model edits the open project through Dafin's own MCP tools. It is the
same tool set Claude or Cursor use from outside (see [MCP.md](MCP.md)), called in-process.

## Opening it

The **speech-bubble button** right of **Agent** in the header opens and hides the **chat window**;
a sentence or a question typed in the header search box (Enter) opens it too and sends the
sentence. The button only shows when there is someone to talk to or watch: Dafin's own AI set up,
or an outside assistant connected through Agent access. The service is set up in **Settings › AI &
Cloud › AI service for chat and AI Fill**. The header's **Agent** button is something else: it
opens **Agent access**, which connects Claude Code, ChatGPT, Cursor or Codex to Dafin.

## The chat window

A floating window of its own (`AssistantWindow.qml`), above the editor: move it by its top bar,
resize it from any edge or corner, hide it with **×** in the top-right corner or Esc. It keeps its
place, size and sidebar state; a place on a monitor that is gone comes back on the editor's.

- **Box:** Enter sends, Shift+Enter starts a new line, **Stop** cancels the request in flight.
- **Saved chats (sidebar):** every conversation is kept on this computer
  (`<AppLocalData>/assistant-chats/`, one JSON file each plus `index.json`, `ChatStore.*`), newest
  first under Today / Yesterday / Previous 7 days / Earlier. Click one to reopen it (and carry on:
  the model gets the same history); **…** or a right-click renames or deletes it (asked once).
  The list button in the top bar hides the sidebar; **+** starts a new chat. Titles are the first
  question (60 characters) until renamed. Pictures the model saw are not kept, only a note that
  there were some. At most 300 chats; the oldest go first. Other chats open only once the AI has
  finished (and no question is waiting).
- **Who to talk to:** when an outside assistant is connected, a dropdown in the top bar switches
  between **Dafin AI** and each connected assistant (Claude Code, Codex, Cursor, ChatGPT…).
  Outside assistants are talked to in their own app: MCP lets them call Dafin, not the other way
  round, so choosing one shows what it is doing in this project (Agent access's tool log, newest
  first) instead of a chat. "Connected" means it introduced itself (MCP `initialize`) or called a
  tool in the last 15 minutes while Agent access is on (`AgentPresence.*`): HTTP keeps no
  connection open, so this is the best Dafin can know.
- **Phases card:** for a new video described in a sentence or two (not an edit such as cutting
  silences or a split screen), the built-in skill has the AI offer once to plan it first: a card
  with the phase map (Discovery › Previs › Production › Post) and **Plan it with me**, **Quick
  start**, **Just make it**. It is an `ask_user` question with `style: "phases"`; see
  `assistant-skill/skills/creative-router/SKILL.md` and `docs/preproduction-pipeline.md`.

The web build keeps the conversation in the popup under the search box.

## Setting it up

| Setting | Notes |
|---|---|
| AI service | **Anthropic (Claude)** or **OpenAI-compatible**: OpenAI itself, or a local server such as Ollama or LM Studio (`http://localhost:11434/v1`). |
| Model | A dropdown (`ModelPicker`). With a key and consent, opening it loads the service's own list (Anthropic `/v1/models`, OpenAI-compatible `/models`, Ollama and LM Studio included; embedding, speech, image and moderation models are left out); before that, or when loading fails, a built-in list (Claude Sonnet 5.5 recommended, Opus 5.5, Haiku 5.5; OpenAI gpt-5-mini, gpt-5; none for a local server). **Other…** types a name. The saved model always shows, even when the list lacks it. Default `claude-sonnet-5-5`. The OpenAI choice notes that an API key is billed apart from a ChatGPT subscription and points to ChatGPT in Agent access. |
| API key | Saved in the same credential store as the asset-provider sign-ins (DPAPI on Windows, the Secret Service keyring on Linux, otherwise a file only your account can read; the panel says when it is not encrypted). `ANTHROPIC_API_KEY` / `OPENAI_API_KEY` in the environment win. A local server needs no key. The key is never put in the conversation, the logs, the usage file or MCP replies. |
| Allow the assistant to see frames | **Off** by default. Off, the model is not offered `frames`/`capture`, and is refused if it asks anyway. On, the pictures go to the AI service and are listed in the Agent images log. |
| Editing knowledge folder | Optional. **Empty = Dafin's built-in editing skill** (Taste Engine knowledge 0.9.3: 14 Skills including production-director and acquisition-director, 10 styles, 22 creator-selected reference notes REF001–REF022, the native contract and research protocol, plus the private Creator Style v6 cards, used only when you ask for that style; source in `assistant-skill/`, compiled into the app, text only, no frames; the package's docs and research logs are in `docs/taste-engine/v0.9.3/`). A folder with your own `SKILL.md` replaces it. Its `SKILL.md` (up to 24,000 characters) is added to the instructions; the model opens other files of it one at a time with the read-only `read_skill_file` tool (`{path, offset}`, 12,000-character pages; a longer file ends with the offset of its next page, so it is read whole instead of cut; only inside the skill, and a symlink in your folder cannot lead outside it — the same reader as MCP `skill_read`). Your own folder is read from disk on each request. |
| Consent | Per AI service. The panel says exactly what is sent and where. **Until a service is set up and agreed to, no network call is made.** |

## What it can and cannot do

- Every edit goes through the normal tools: `apply` is one undo step; Ctrl+Z works as usual.
- Protected ranges and the "Ask before irreversible agent actions" dialog apply to the panel
  exactly as to an outside agent: a model can never confirm for you.
- **Questions.** When a real choice changes the result, the model can ask one multiple-choice
  question. It shows as buttons with **Skip** and **Not sure**; only a click answers it, never
  text typed in the chat. The answer is a preference, not permission. It expires if the project
  changes before you click.
- A request is stopped after 40 tool calls; ask again to continue.

## AI Fill (timeline)

The **✦ AI Fill** button on the timeline toolbar uses the same AI service. Drag across the timeline
to mark a space (a click marks 3 s), describe what goes there in the card beside it, and press
Enter. The model gets a conversation of its own, separate from the chat, with every tool the
chat has (so a request can reach beyond the space: "…and arrows on the next clip") plus two more:

| Tool | What it does |
|---|---|
| `check_fill({json \| svg})` | Parse a document and report what will draw and what is skipped, without placing it. |
| `fill_region({json \| svg, title})` | Place the animation exactly on the marked space (on the drawn row when it is a free graphic lane, else on a new graphic track right above it), or, for **Change it** / **Try again**, give the clip there a new version. One undo step. Calling it again within the same request replaces that request's version. |

Protected ranges, the irreversible-action dialog and "Allow the assistant to see frames" apply as in
the chat, and an `ask_user` question shows as buttons on the AI Fill card. A document file is read
in, so each version (its request, document and time) keeps its own copy; versions are saved with the
project, up to 20, and the card's **◀ Version N of M ▶** switches between them as an undoable edit.
Everything else the AI does is ordinary edits (Ctrl+Z). 40 tool calls per request, as in the chat.
Token use is shown and logged as for the chat.

**Empty space.** A space can be drawn anywhere: on an empty row, below the last row, or in a
project with no tracks. The animation still lands exactly on it, on a graphic track made for it
when no free one is there. When nothing that draws is under the space (audio and adjustment layers
do not count), the model is told there is no footage to show through: an overlay keeps a
transparent background, and a request for a full-frame design (a title card, an intro, a
background) fills the whole canvas. With footage under it, the background stays transparent.

**Mark area in preview.** Under the description, **Mark area in preview** turns the preview into
a drag-a-box mode: drag where the animation should go. **Point here** waits for one click on the
spot an arrow or callout should point at. Esc (or a right click on the preview) leaves either mode
and keeps what was marked; **Clear** removes both. The box and point are in canvas pixels, shown on
the preview while the card is open, and can be adjusted afterwards (drag the box to move it, its
corners to resize it, the point to move it). They go with the request as `area {x, y, w, h}` and
`point {x, y}`: the request says "Target area on the canvas: x 100..500, y 200..400 (400x200 px)"
and "Point on the canvas: x 960, y 540", and the instructions ask for the main element inside the
area and an arrow or callout aimed at the point. Each version keeps the target it was made with
(saved with the project; projects from before have none), so switching versions shows that
version's target, and **Change it** / **Try again** start from it. Adjust or clear it before
pressing them to aim somewhere else.

## Token use

Shown under the message box after each request, as the provider reports it (input, output,
read from cache). Nothing is estimated: a number the provider does not send is "unknown". Each
request also adds a row to `assistant-usage.csv` in Dafin's local data folder (path shown in the
settings): time, provider, model, the four token counts, model calls, tool calls, failed tool
calls, duration, a short project fingerprint before and after, and the outcome (`ok`, `error`,
`stopped`, `limit`).

## Not yet

Answers arrive whole, not word by word; the chat window floats over the editor rather than docking
into a workspace; saved chats are not searchable yet; a running render or transcription started by the model keeps running after Stop.

## Code

`src/app/assistant/` — `LlmProtocol.*` (request/reply formats of both services, pure),
`LlmTransport.*` (network, swappable for tests), `AssistantController.*` (conversation, tool
loop, settings, keys, usage). Tools run through `drift::mcp::runTool` (`McpServer.cpp`), shared
with the MCP server. UI: `src/qml/components/assistant/` (the chat window: `AssistantWindow`, `AssistantChatList`,
`AssistantConversation`, `AssistantAgentActivity`, `AssistantPhasesStrip`, helpers in
`AssistantChatLogic.js`), `ChatStore.*` (saved chats), `AgentPresence.*` (connected assistants),
`src/qml/components/shell/SearchChatPanel.qml` (the web build's chat) and `SettingsAiServiceSection.qml` (settings). AI Fill: `TimelineAiFillOverlay.qml` and `TimelineAiFillCard.qml` (timeline),
`AiFillTargetOverlay.qml` (the area and point on the preview, state in `ShellBridge.aiFillTarget` /
`aiFillMarkMode`), `AppController::commitAiFill` / `aiFillVersions`, `GeneratedVersion` (`area`,
`point`) in `VectorSource.*`. Tests: `tst_mcp` `assistant*` and `aiFill*`, `tst_chatstore`, `tst_agentpresence`,
`tst_assistantchat` (QML helpers), `tst_core`
`aiFillHistoryKeepsVersions`.
