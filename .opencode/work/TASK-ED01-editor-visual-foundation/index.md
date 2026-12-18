# ED-01 — Editor Visual Foundation

## Current state
- **Completed**: T1, T2, T3, T4, T5 (+ T5 refinement), T6 (layout persistence + default-layout/font/theme refinement), T7 (final verification)
- **Next**: user-directed follow-up or closure
- **Mode**: manual standalone (no child agents, no model overrides)

## Recent milestone
**ED-01-T7 verification** (2026-12-18): comprehensive verification sweep of T1–T6 deliverables
- **Validation 1 (native tests)**: engine_tests PASS (exit 0, silent = success), run from temp cwd
- **Validation 2 (MinGW build)**: clean build 69/69 steps, zero warnings, disassembly identical to canonical build
- **Validation 3 (Wine smoke)**: editor stable 26,000 frames / ~155s, zero ERROR/WARN, clean WM_CLOSE shutdown (exit 0); runtime stable 30s / 66 frames, zero errors
- **Regression checks**: engine tests pass, runtime independent of editor deps (link + include verified), engine/editor boundary respected
- **T6 refinements re-validated**: ini persistence harness 20/20 PASS, geometry probe 15/15 PASS (ASan build matches current source), build marker v11, font vendored, corrupt-ini recovery code confirmed
- **Diff review**: coordination files (index.md, orchestration.md, handoff ED-01-T7.md) + build marker v11 in EditorApplication.cpp — no other code/engine/editor/runtime changes; uncommitted for user review (no commits/pushes)
- **Build marker**: bumped to v11 T7-verification-complete, rebuilt, deployed to Windows desktop (hash-verified)
- **Deployment**: mlx_launcher.exe + DLLs + DejaVuSans.ttf copied to /mnt/c/Users/Gamer/Desktop/MLX-Engine/builds/ (sha256 verified)

## Artifacts
- `.opencode/work/TASK-ED01-editor-visual-foundation/orchestration.md` — task status table
- `.opencode/work/TASK-ED01-editor-visual-foundation/tasks/` — per-task contracts
- `.opencode/work/TASK-ED01-editor-visual-foundation/handoffs/` — per-task findings/validation
- `AGENTS.md` — project context, conventions, build workflow
- `/mnt/c/Users/Gamer/Desktop/MLX-Engine/builds/mlx_launcher.exe` — latest build (2026-12-18, v11)
- `/tmp/opencode/build-mingw/` — canonical MinGW build output
- `/tmp/opencode/verify/t7_deploy_hashes.txt` — deployment hash verification

## Validation status
- **DIRECT** (inspected/executed): 
  - Native tests: engine_tests PASS (exit 0)
  - MinGW clean build: 69/69 steps, zero warnings, disasm identical
  - Wine smoke editor: 26k frames / 155s stable, 0 errors, clean shutdown
  - Wine smoke runtime: 30s / 66 frames stable, 0 errors
  - T6 ini harness: 20/20 PASS (re-validated 2026-12-18)
  - T6 geometry probe: 15/15 PASS (ASan build, matches current source)
  - Runtime independence: link + include verified (no editor deps)
  - Engine/editor boundary: engine/ does not include editor/ headers
  - Build marker: v11 T7-verification-complete (confirmed in EditorApplication.cpp:75)
  - Deployment: hash-verified copy to Windows desktop (exe + DLLs + font)
  - Git status: 0e43a1b + uncommitted T7 coordination files (index.md, orchestration.md, handoff) + build marker v11
- **INFERRED** (derived): 
  - T6 restart persistence (criterion 2): code-level evidence from ini harness + EditorUI.cpp
- **PENDING GATE** (graphical validation requires Windows + X server): 
  - Visual polish verification (font rendering, tab colors, toolbar spacing)
  - Win32/DX11 UI fidelity (Wine is not proof of Windows graphics stack)

## Rules
- One task in progress at a time; handoff created BEFORE substantial work
- Every milestone: MinGW Release build must pass
- No commits/pushes without explicit user approval; show diff first
- Graphical criteria never claimed without real graphical environment
- Build artifacts copied to Windows desktop per user workflow