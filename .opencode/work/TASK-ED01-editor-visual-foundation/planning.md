# Planning — ED-01 Editor Visual Foundation & Docking

Internal doc (English). Evidence tags: DIRECT (inspected/executed) / INFERRED / UNVERIFIED.

## 1. Current state (evidence)

### 1.1 ImGui vendoring (DIRECT)
- third_party/imgui is a stripped 1.92.8 WIP copy: 0 matches for `DockingEnable`; no docking.
- Official clone /tmp/opencode/imgui-src/imgui-docking (ocornut/imgui `docking` branch,
  commit 5dbebdb): IMGUI_VERSION "1.93.2 WIP", IMGUI_VERSION_NUM 19312 (grep, this session);
  has ImGuiConfigFlags_DockingEnable; backends include imgui_impl_win32.{h,c} and
  imgui_impl_dx11.{h,cpp}.
- third_party/ImGuizmo is vendored v1.92.5 WIP with IMGUI_VERSION_NUM >= 18723 guards;
  compatibility with 1.93.2 must be PROVEN by build (T1 acceptance).
- NOTE: `ImGui::LoadDefaultLayoutAtCenterOfMainWindow` does NOT exist at 5dbebdb
  (grep count = 0, DIRECT). Reset Layout must use an explicit default-dock-setup approach.

### 1.2 Input wiring gap (DIRECT, grep-verified previously)
- `ImGui_ImplWin32_WndProcHandler` is never called outside third_party/.
- src/core/Window.cpp HandleMessage handles only native messages (WM_SIZE, WM_CLOSE,
  WM_MOUSEMOVE, WM_LBUTTONDOWN/UP, WM_MOUSEWHEEL, WM_COMMAND/WM_NOTIFY, WM_DESTROY) and
  falls back to DefWindowProc. WM_KEY* never reaches ImGui.
- Consequence: ImGui renders but is fully non-interactive. Must be fixed before new UI (T2).

### 1.3 Frame flow (DIRECT)
EditorApplication::OnFrame: BeginFrame(clear) -> editorUi_.BeginFrame() -> editorUi_.Update()
(SceneView + HierarchyPanel + InspectorPanel + "Tools" window) -> selection sync -> camera
matrices -> sceneRenderer_.Render() -> editorUi_.EndFrame() (ImGui Render + RenderDrawData)
-> engineContext_.EndFrame() -> throttled SaveSceneIfChanged (1 s).
3D renders into the DX11 back buffer between ImGui BeginFrame/EndFrame; ImGui draw data is
composited ON TOP. The "Scene" ImGui window currently uses opaque WindowBg over the viewport.

### 1.4 Native controls to migrate (DIRECT)
- editor/core/EditorApplication.cpp: catalogTree_ (9101), sceneTree_ (9102), btnDelete_ (9201),
  back-to-project-browser via 9001; payload encoding (type<<32)|value (None=0/Asset=1/Entity=2).
- RefreshSceneTree mislabels the scene root group "Assets" (known issue; fix consciously in T5).
- ViewportController reserves 260 px for native panels (reservedPanelHeight_ = 260); docking
  replaces that reserved area.
- Logger (include/core/Logger.h, src/core/Logger.cpp): singleton, ofstream (log/engine.log in
  CWD) + std::cout, mutex-guarded; NO in-memory sink -> Console panel needs one (T5).

### 1.5 Environment (DIRECT)
- MinGW toolchain /tmp/opencode/mlxtc, toolchain file /tmp/opencode/mingw-toolchain.cmake,
  build dir /tmp/opencode/build-mingw, Wine prefix /tmp/opencode/wineprefix (all present).
- Compiler binary name in /tmp/opencode/mlxtc/bin to be re-confirmed at T1 (the exact
  x86_64-w64-mingw32-g++.exe probe did not print ok this session; baseline logs prove builds
  worked earlier).
- No X server running; graphical validation = pending gate.
- Native test command (conda g++, run from a temp cwd because tests write relative paths):
  x86_64-conda-linux-gnu-g++ -std=c++20 -I. -Iinclude -Ithird_party/tinygltf
  tests/TestMain.cpp tests/ecs_world_tests.cpp tests/scene_asset_tests.cpp
  engine/ecs/World.cpp engine/scene/SceneAsset.cpp engine/scene/SceneAssetSerialization.cpp

## 2. Decisions

- D1 (ImGui upgrade): replace the stripped vendored ImGui with official `docking` branch
  sources pinned at commit 5dbebdb (1.93.2 WIP). Keep official LICENSE.txt; add
  third_party/imgui/VERSION.md recording version + provenance. Task explicitly permits this.
- D2 (input wiring, engine-safe): add a GENERIC pre-dispatch message hook to core::Window
  (std::function hook or virtual), invoked at the top of Window::HandleMessage before native
  handling/DefWindowProc. EditorApplication installs ImGui_ImplWin32_WndProcHandler.
  Engine core keeps zero ImGui includes/symbols. ImGui capture state (WantCaptureMouse /
  WantTextInput) must gate camera/gizmo input to avoid double handling.
- D3 (central Scene docking): keep the DX11 viewport covering the window area owned by the
  central dock node; "Scene" ImGui window with TRANSPARENT background over it so the 3D render
  shows through; viewport rect derived from the dockspace node bounds. ViewportController's
  260 px reservation is retired when docking owns the layout. Document the ImGui dockspace
  limitation: 3D is not a dedicated render target (ED-02+); floating panels can overlap the
  viewport — temporary and justified per spec.
- D4 (config path): io.IniFilename = %LOCALAPPDATA%/MLX/Engine/editor_layout.ini via
  SHGetKnownFolderPath(FOLDERID_LocalAppData). Never the exe dir. Safe recovery: invalid/
  corrupt ini -> start with default layout, log warning, never crash.
- D5 (Reset Layout): LoadDefaultLayoutAtCenterOfMainWindow is unavailable at 5dbebdb (DIRECT).
  Reset = re-apply the explicit default dock layout code (same function used at first run),
  rewrite the ini, and refocus the default window set. Verify behavior in T6.
- D6 (notifications): small editor-local toast/notification queue drawn by EditorUI (no new
  framework). Save failures (SceneRepository outError path) surface as error toasts, never as
  success. Real events only.
- D7 (Console sink): thread-safe in-memory ring buffer + observer callback added to
  core::Logger; file/stdout behavior unchanged; Console panel drains on the main thread.
- D8 (UI language + menus): English UI. Menu categories exactly File, Edit, Assets,
  GameObject, Component, Tools, Window, Help. Only real operations; items without a real
  operation are disabled with an explanation tooltip or omitted; no fake controls.

## 3. Milestones

| ID | Milestone | Key acceptance |
|----|-----------|----------------|
| T1 | ImGui docking upgrade | All-targets MinGW build passes (ImGuizmo compiles vs 1.93.2); version pinned |
| T2 | Input wiring | ImGui interactive (or pending-gate note); engine core ImGui-free; input flows preserved |
| T3 | Theme + dockspace | Spec palette; DockingEnable; default docked layout with Scene centered/transparent |
| T4 | Menu/toolbar/status/notifications | Real operations only; save failure surfaces as notification |
| T5 | Panels migrated | Project/Hierarchy/Inspector/Console functional; native trees removed; Logger sink |
| T6 | Layout persistence | Layout survives restart; Reset Layout works; corrupt ini recovers safely |
| T7 | Verification + report | Native tests + MinGW build + Wine smoke; honest criterion-by-criterion report |

## 4. Risks

- R1: ImGuizmo 1.92.5 vs ImGui 1.93.2 API drift -> caught by T1 build; if broken, minimal
  documented fix in vendored ImGuizmo (no blind version bumps).
- R2: Message routing breaks existing editor camera/gizmo input -> T2 verifies orbit, gizmo
  drag, tree selection, shortcuts; gate on ImGui capture flags.
- R3: Dockspace vs 260 px reserved layout interplay -> viewport rect must equal central node
  rect; aspect/picking math verified in T3.
- R4: Wine cannot validate visuals -> graphical criteria recorded as pending gate, never claimed.
- R5: Corrupt ini / first run -> recovery path tested with an injected garbage ini (T6).
- R6: Logger sink thread-safety -> mutex-protected ring; UI reads on main thread only (T5).

## 5. Verification strategy

- Every milestone: MinGW Release build of ALL targets (ninja; PATH=/tmp/opencode/mlxtc/bin),
  exit code + no new warnings. Release only for Wine (_DEBUG enables D3D11 debug layer Wine
  lacks). Exes run from build dir (assets/shaders resolved from CWD).
- T2/T6/T7: Wine smoke runs where possible; no X server => pending gate, recorded honestly.
- T7: re-run native pure-C++ tests; full diff review; no commits/pushes without approval.