# TASK-ED01 — Editor Visual Foundation & Docking (ED-01)

- Demand: ED-01 — modular editor shell for MLX Engine (Win32 + DX11 + Dear ImGui + ImGuizmo).
- Repo: /opt/test/MLX-Engine — branch master, baseline 4d958d3, clean tree at kickoff (DIRECT).
- Execution mode: manual standalone (this session). No delegation; the user forbade external
  implementer agents. Contract kept for persistence/auditability only.
- Status: IN_PROGRESS (contract written; implementation not started).

## Scope
Dark-theme editor shell with functional docking: dockable Hierarchy / Inspector / Project /
Console panels, menu bar, toolbar, status bar, notifications, layout persistence + Reset
Layout — preserving ALL existing functionality (legacy ECS, glTF, project/scene structure,
editor/runtime separation).

## Preserved constraints
C++20, CMake, DX11, Win32, Dear ImGui, ImGuizmo. No new UI framework, no ECS replacement,
no full rewrite, no harness changes. No editor-only dependencies in the engine. UI on the
main thread. Respect DX11 ownership rules.

## Out of scope (ED-02+)
Dedicated Scene View render target, picking, advanced camera nav, new gizmos, Play/Pause/Step,
Game View, new asset pipeline, hot reload, undo/redo, profiler, ECS debugger, plugin system,
Vulkan/DX12.

## M0 (scene save) rules respected
Dirty tracking, explicit save, save failures shown (never as success), no per-frame autosave,
no parallel scene persistence.

## Structure
- planning.md — technical plan and decisions (evidence-tagged)
- orchestration.md — human-readable status projection
- tasks/ED-01-T*.md — per-task contracts
- handoffs/ED-01-T*.md — evidence + results (created when each task starts)

## Acceptance criteria provenance
The 25 acceptance criteria originate from the original ED-01 request. No spec file exists in
the repo (searched: no *ed-01*/*ed01* files under /opt/test). The criterion list will be
reconstructed from the task brief captured in the session checkpoint and enumerated in the
final report with per-criterion evidence; anything not directly verifiable is marked
"Nao validado" with the reason (e.g., no graphical environment).

## Baseline evidence (before any change)
- Native pure-C++ tests: PASS (exit 0) — logs in /tmp/opencode/ed01-baseline/ (DIRECT).
- MinGW build of all targets: PASS (exit 0) — configure.log + build.log there (DIRECT).
- Graphical validation: PENDING GATE — no X server available (socket /tmp/.X11-unix/X0
  exists but times out; no Xvfb; no root/apt). Wine runs do NOT prove Win32/DX11 UI.
  Never claimed as validated.

## Final report
Structured report in Brazilian Portuguese with honest per-criterion states
(Atendido / Parcialmente atendido / Nao atendido / Bloqueado / Nao validado) and final status
(COMPLETED / PARTIALLY_COMPLETED / BLOCKED / FAILED). No fabricated screenshots.
No commits/pushes without explicit user approval (diff shown first).