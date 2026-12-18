# Orchestration — ED-01

Mode: manual standalone. Single worker = this session; no child agents, no model overrides,
no external implementers (user constraint). Human-readable projection; per-task contract
files + handoffs are the working records.

## Task status

| Task | Title | Status | Handoff |
|------|-------|--------|---------|
| ED-01-T1 | ImGui docking upgrade (5dbebdb) + CMake + build proof | COMPLETED (2026-12-15) | handoffs/ED-01-T1.md |
| ED-01-T2 | Win32 -> ImGui input wiring (engine-safe hook) | COMPLETED (2026-12-15) | handoffs/ED-01-T2.md |
| ED-01-T3 | Dark theme + DockingEnable + main dockspace (Scene center) | COMPLETED (2026-12-16, aef14a4) | handoffs/ED-01-T3.md |
| ED-01-T4 | Menu bar / toolbar / status bar / notifications | COMPLETED (2026-12-16) — graphical validation pending | handoffs/ED-01-T4.md |
| ED-01-T5 | Dockable panels Project/Hierarchy/Inspector/Console (+ Logger sink) | COMPLETED (2026-12-18) — build + tests pass; graphical validation confirmed on Windows | handoffs/ED-01-T5.md |
| ED-01-T6 | Layout persistence (config path) + Reset Layout + recovery + default-layout/font/theme refinement | COMPLETED (2026-12-18) — build + native tests + T6 harness 20/20 + geometry probe 15/15 pass; graphical/Wine smoke = pending gate | handoffs/ED-01-T6.md |
| ED-01-T7 | Verification (native tests, MinGW build, Wine smoke) + final report | NOT_STARTED | handoffs/ED-01-T7.md |

## Rules
- One task in progress at a time; handoff created BEFORE substantial work of a task and
  persisted with evidence-linked findings before moving to the next task.
- Every milestone: MinGW Release build of all targets must pass.
- No commits/pushes without explicit user approval; show diff first.
- Graphical criteria are never claimed without a real graphical environment; recorded as
  pending gate (no X server currently; Wine does not prove Win32/DX11 UI).
- Honest criterion states in the final report; fabricated evidence is forbidden.
- Build artifacts copied to Windows desktop per user workflow (AGENTS.md convention).

## Current milestone
T6 completed + refined (2026-12-18): ini persistence under %LOCALAPPDATA%/MLX/Engine/editor_layout.ini, corrupt-ini recovery, Reset Layout rewrite; then default-layout fix (bottom tab region spans full width under Hierarchy+Scene, Inspector right full-height), DejaVu Sans font vendored, theme polish. MinGW build + native tests pass; T6 harness 20/20 + geometry probe 15/15 pass; deployed exe + font current (hash-verified). Uncommitted diff pending user approval for commit. Graphical/Wine smoke = pending gate (no X server). Next: ED-01-T7 (final verification) or user-directed follow-up.