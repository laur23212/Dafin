# Recipes: exact op sequences for common jobs

Each recipe is a sequence of real Dafin ops for one job, with the checks that prove it worked. They are starting points: the user's request, protected ranges and Dafin's own tool results outrank them. Before calling an op you have not used in this session, read its schema with `toolbox({ops:["name"]})`.

| Job | Recipe |
|---|---|
| Last pass before export: find and fix the amateur tells, export, check the file | `finish-and-check.md` |
| Talking head: dead air, fillers, retakes, captions | `talking-head-clean.md` |
| A vertical short from a horizontal edit | `vertical-short.md` |

Every recipe ends the same way: `edit_report` with no fails left (or each remaining one explained), `history_diff` from the snapshot you took at the start, and a report of what changed and how to undo it (`undo_to`).
