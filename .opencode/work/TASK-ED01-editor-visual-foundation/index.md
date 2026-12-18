# ED-01 — Editor Visual Foundation

## Current state
- **Completed**: T1, T2, T3, T4, T5
- **Next**: T6 (layout persistence) or user graphical validation of T5
- **Mode**: manual standalone (no child agents, no model overrides)

## Recent milestone
**ED-01-T5** (2026-12-18): Dockable panels Project/Hierarchy/Inspector/Console + Logger sink
- Native Win32 tree controls migrated to ImGui panels
- Thread-safe Logger ring buffer + Console panel with filter/clear
- Scene root label fixed ("Assets" → "Objects")
- Build + tests pass; Windows deployment ready (exe + DLLs on desktop)

## Artifacts
- `.opencode/work/TASK-ED01-editor-visual-foundation/orchestration.md` — task status table
- `.opencode/work/TASK-ED01-editor-visual-foundation/tasks/` — per-task contracts
- `.opencode/work/TASK-ED01-editor-visual-foundation/handoffs/` — per-task findings/validation
- `AGENTS.md` — project context, conventions, build workflow
- `/mnt/c/Users/Gamer/Desktop/MLX-Engine/builds/mlx_launcher.exe` — latest build (2026-12-18)

## Validation status
- **DIRECT** (inspected/executed): build passes, native tests pass, git status, deployment copy
- **INFERRED** (derived): code-level acceptance checks for T5 panels
- **UNVERIFIED**: graphical validation (no X server; pending user testing on Windows)

## Rules
- One task in progress at a time; handoff created BEFORE substantial work
- Every milestone: MinGW Release build must pass
- No commits/pushes without explicit user approval; show diff first
- Graphical criteria never claimed without real graphical environment
- Build artifacts copied to Windows desktop per user workflow