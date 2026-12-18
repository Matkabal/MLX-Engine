# ED-01 — Editor Visual Foundation

## Current state
- **Completed**: T1, T2, T3, T4, T5 (+ T5 refinement), T6 (layout persistence + default-layout/font/theme refinement)
- **Next**: T7 (final verification) or user-directed follow-up
- **Mode**: manual standalone (no child agents, no model overrides)

## Recent milestone
**ED-01-T6 refinement** (2026-12-18): default dock layout fix + font + theme polish
- Default layout: corrected split order Right->Down->Left so the bottom tab
  region (Project/Console/Tools, ~75% width) spans full width under Hierarchy
  + Scene; Hierarchy top-left ~20%, Scene top-center ~75%, Inspector right
  full-height ~25%. Project is the initially active bottom tab.
- Font: vendored DejaVu Sans TTF (permissive Bitstream Vera license) under
  third_party/fonts/, copied next to each exe by CMake mlx_copy_runtime_content();
  loaded from the exe dir via core::Paths::ExeDirectory() with graceful fallback.
- Theme: button state colors, active-tab overline identification, tab dimming,
  standardized control heights/spacing; dark compact identity preserved.
- Build marker bumped to v10 layout-default-fix-font-refinement.
- MinGW build + native tests pass; T6 harness 20/20; geometry probe 15/15
  (default-layout proportions + bottom tab binding, native headless).
- Deployed to builds/ (exe + DejaVuSans.ttf; DLLs hash-verified unchanged).
- Graphical/Wine smoke = pending gate (no X server)

## Artifacts
- `.opencode/work/TASK-ED01-editor-visual-foundation/orchestration.md` — task status table
- `.opencode/work/TASK-ED01-editor-visual-foundation/tasks/` — per-task contracts
- `.opencode/work/TASK-ED01-editor-visual-foundation/handoffs/` — per-task findings/validation
- `AGENTS.md` — project context, conventions, build workflow
- `/mnt/c/Users/Gamer/Desktop/MLX-Engine/builds/mlx_launcher.exe` — latest build (2026-12-18)

## Validation status
- **DIRECT** (inspected/executed): build passes, native tests pass, T6 harness 20/20 (2026-12-18T14:40Z), geometry probe 15/15 (2026-12-18), git status, deployment copy (exe + font hash-verified), code evidence for criteria 1/3/4/5, Windows graphical validation (screenshots + user confirmation) for T1–T5 scope
- **INFERRED** (derived): code-level acceptance checks for T6 restart persistence (criterion 2)
- **UNVERIFIED**: graphical/Wine smoke for T6 criteria 2/4 + refinement visual polish (no X server — pending gate)

## Rules
- One task in progress at a time; handoff created BEFORE substantial work
- Every milestone: MinGW Release build must pass
- No commits/pushes without explicit user approval; show diff first
- Graphical criteria never claimed without real graphical environment
- Build artifacts copied to Windows desktop per user workflow