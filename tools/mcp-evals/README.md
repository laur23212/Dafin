# MCP editing evals

Fixed tasks for agents that edit through Dafin's MCP, scored with Dafin's own reports
(`edit_report`, `verify_export`, `history_diff`). Use them to see whether a change to the
built-in skill, an op description or the model actually makes the edits better: run the same
task before and after, then compare.

They measure what can be measured: flash frames, black flashes, hard audio cuts, caption speed
and placement, true peak, length. Taste is not in the score; read the agent's report and look at
the result too.

## Run

1. Open Dafin and turn on Settings › AI › Agent access (or start `drift --headless --mcp-port 4731`,
   which prints its key). `setup` replaces the open project with a new one: save your work first.
2. Build the task's project:
   `python3 run.py setup messy-short --url http://127.0.0.1:4731/mcp --token <key>`
   It writes generated media and `eval-state.json` to a temporary folder and prints the prompt.
3. Paste the prompt into the agent you are testing and let it finish.
4. Score it:
   `python3 run.py check messy-short --state <eval-state.json> --url ... --token ... --out results/a.json`
5. After a change, repeat 2–4 into `results/b.json` and run
   `python3 run.py compare results/a.json results/b.json`.

`--url` and `--token` can also come from `DAFIN_MCP_URL` and `DAFIN_MCP_TOKEN`. Python standard
library only. `python3 run.py list` shows the tasks.

## Tasks

| Task | Media | What it checks |
|---|---|---|
| `messy-short` | generated stills and tones | a vertical edit with a black flash, a one-frame flash, hard audio cuts, a clipping tone and an unreadable caption under the Shorts buttons: no fails left, no hard cuts, caption speed and safe area, true peak ≤ -1 dBTP, content kept |
| `talking-head` | your recording (`--media`) | dead air and fillers cut, no clicks, captions present and readable, shorter than before |

A task is one JSON file in `tasks/`: the media to generate, the timeline to build (placed with
`apply` and `$ref`), the prompt, and `checks` — an op, its arguments and `[path, op, value]`
expectations on its reply (`$before.<path>` reads the report taken at setup).

## Limits

- One run of one agent is one sample. Agents vary between runs; run a task a few times before
  trusting a difference.
- The generated media have no speech, so `messy-short` does not test cutting by transcript.
- `new_project` may ask in the editor before it discards unsaved changes; answer there.
