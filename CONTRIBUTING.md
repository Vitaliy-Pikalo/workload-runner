# Working in small checkpoints

- Make one logical behavior change per commit. Include its focused tests.
- Keep each committed code checkpoint buildable and its tests passing.
- Use clear conventional commit subjects: `feat`, `fix`, `test`, `docs`, `ci`, or `chore`.
- Run relevant checks before committing and push working checkpoints separately.
- Preserve history; do not squash or rewrite published checkpoints unless requested.
- Update the checkpoint guide at meaningful milestones.
- Record measured results with the command, environment and revision.
- Keep planned features distinct from demonstrated behavior.

## Milestone planning

Before a substantial milestone, outline approximately 16-24 useful checkpoints
when its scope supports that level of detail. Separate contracts, prerequisites,
individual behaviors, failure handling, CLI integration, regression coverage and
learning notes where each produces an independently useful checkpoint.

Each code checkpoint must build and pass its relevant tests before its separate
push. Include focused tests with the behavior they establish. Documentation-only
checkpoints should explain a concrete decision, contract or completed result.
Treat the range as a planning preference: do not add empty commits, mechanically
split files, leave broken intermediate states, or inflate a small change to meet
a quota. Use actual timestamps and preserve published history.
