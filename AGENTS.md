# MLX-Engine (DX11Study) — Agent Guide

Persistent context anchor for this repository. Read this first when resuming work;
it records verified state, not intentions. Claims marked DIRECT were inspected or
executed in this workspace.

## What this project is
A C++20 DirectX 11 game-engine study project (Win32 + D3D11 + ImGui + ImGuizmo).
Windows-first. Contains two executables:
- `mlx_launcher` — full editor (project browser, scene hub, viewport, hierarchy,
  inspector, gizmos, asset catalog). Entry: `src/main.cpp` → `editor::EditorApplication`.
- `mlx_runtime` — runtime player (fallback scene only). Entry: `runtime/main.cpp`
  → `runtime::RuntimeApplication`.

## Repository layout
- `engine/` — newer modular code: `core/` (Application, EngineContext, ProjectManager),
  `ecs/` (NEW World/Archetype ECS), `scene/` (SceneManager, SceneAsset,
  SceneAssetSerialization, Guid), `math/` headers.
- `src/` — older layer: `core/` (Window, Logger, InputController, CameraController),
  `assets/` (AssetManager, GltfLoader, SceneRepository...), `scene/` (Scene,
  SceneRenderer, systems), `renderer/` (Dx11Context, ShaderLibrary...), `editor/`
  (panels), `ecs/` (LEGACY entity ids), `input/`.
- `include/` — public headers mirroring `src/` and `engine/` subtrees
  (e.g. `include/assets/SceneRepository.h`, `include/scene/Scene.h`).
- `editor/` — editor-only TUs (EditorApplication, ViewportController).
- `tests/` — pure C++20 tests (TestMain, ecs_world_tests, scene_asset_tests).
- `third_party/` — imgui, ImGuizmo, tinygltf, stb, json.hpp (nlohmann).
- `shaders/`, `assets/` — runtime content, copied next to executables by CMake.

## Critical pitfalls (verified)
1. TWO ECS coexist. Legacy `ecs::Entity` (uint32; 20-bit index + 12-bit generation;
   `kInvalidEntity = 0`) drives the real app. `engine::ecs::World` is the new one,
   used by tests only. Do not mix them.
2. Test binaries write `build/tests/scene_asset_roundtrip.json` to a RELATIVE path —
   always run them from a temporary working directory.
3. Editor and runtime resolve `assets/` and `shaders/` relative to the process CWD —
   run the exe from a directory that contains them (build dir or a copy next to the
   project content).
4. MinGW ignores MSVC `#pragma comment(lib, ...)`: imgui's DWM usage needs an
   explicit `dwmapi` link (fixed in CMakeLists.txt under `if(MINGW)`).
5. `_DEBUG` enables `D3D11_CREATE_DEVICE_DEBUG` — always build Release.

## Building on this Linux machine (DIRECT)
No system compiler; user-local toolchains under /tmp/opencode (tmpfs — LOST ON
REBOOT; re-create if missing):
- Native C++20 toolchain: `/tmp/opencode/mlxtc/bin` (micromamba conda-forge:
  `x86_64-conda-linux-gnu-g++`, cmake, ninja).
- Cross toolchain (system, installed via apt): `x86_64-w64-mingw32-g++` (GCC 13).
- CMake toolchain file: `/tmp/opencode/mingw-toolchain.cmake`.
- Build dir: `/tmp/opencode/build-mingw` (keeps repo clean).

Configure:
```
PATH=/tmp/opencode/mlxtc/bin:$PATH cmake -S . -B /tmp/opencode/build-mingw -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=/tmp/opencode/mingw-toolchain.cmake -DCMAKE_BUILD_TYPE=Release
```
Build: `ninja -C /tmp/opencode/build-mingw <target>`
MinGW runtime DLLs (`libstdc++-6.dll`, `libgcc_s_seh-1.dll`) are copied next to the
exe from `/usr/lib/gcc/x86_64-w64-mingw32/13-win32/`.

On Windows use Visual Studio / MSVC instead; the CMake project is MSVC-oriented
(`/W4 /permissive-`).

## Testing
Pure-C++ subset (ecs + scene asset) compiles natively on Linux:
```
x86_64-conda-linux-gnu-g++ -std=c++20 -I. -Iinclude -Ithird_party/tinygltf \
  tests/TestMain.cpp tests/ecs_world_tests.cpp tests/scene_asset_tests.cpp \
  engine/ecs/World.cpp engine/scene/SceneAsset.cpp \
  engine/scene/SceneAssetSerialization.cpp -o engine_tests
```
Native test binary (from a temporary working directory — see pitfall 2):
```
cd /tmp && /tmp/opencode/build-mingw/engine_tests.exe
```
EXIT=0 means PASS (the binary is silent on success).

## Deliverable: build + copy to the Windows desktop (user workflow)
Every build update goes to the project folder on the user's Windows desktop —
NEVER the loose Desktop root. Canonical deploy layout (already in place at
`/mnt/c/Users/Gamer/Desktop/MLX-Engine`):
```
cp /tmp/opencode/build-mingw/mlx_launcher.exe /tmp/opencode/build-mingw/libgcc_s_seh-1.dll /tmp/opencode/build-mingw/libstdc++-6.dll /mnt/c/Users/Gamer/Desktop/MLX-Engine/builds/
```
- Deploy target: `/mnt/c/Users/Gamer/Desktop/MLX-Engine/builds/` (Windows user `Gamer`).
  Overwrite the previous exe there; keep the build dir `/tmp/opencode/build-mingw`
  as the canonical build output.
- MinGW runtime DLLs (`libgcc_s_seh-1.dll`, `libstdc++-6.dll`) must always accompany
  the exe in `builds\` — Windows needs them next to the executable.
- The exe resolves `assets/` and `shaders/` from the process CWD, so run from the
  project root `C:\Users\Gamer\Desktop\MLX-Engine` (it contains `assets/` and
  `shaders/`); see "Windows test environment" below for the full run workflow.

## Git state (DIRECT)
- Branch `master`; `origin` = `/opt/mlxengine/MLX-Engine` (local clone source).
- `github` = `https://github.com/Matkabal/MLX-Engine.git` (remote added 2026-12-16).
- `6e614ae` clean commit (base, 9 commits by matkabal)
- `93ed41f` Fix scene asset load to preserve GUIDs and parent hierarchy
- `e98e79d` Link dwmapi for MinGW builds of imgui backend
- `78bd059` Throttle editor scene saves and write only on content change
- `79fb5ec` Remove per-frame DEBUG traces that flooded the engine log
- `4d958d3` Guard scene and material JSON loading against malformed input
- `f5ba1a7` Upgrade Dear ImGui to 1.93.2 WIP for docking support
- `2dd2d4f` Add ImGui input hook via Window message pre-handler
- `dd6198b` Implement editor shell with ImGui dockspace, dark theme, and Scene View integration
- `aef14a4` feat(editor): dockable ImGui panels with offscreen scene render target (T3)
- `0d94eaf` fix(editor): T4 toolbar and status bar rendering in dedicated regions
- `7a9a5a9` docs: update T4 handoff with graphical fix details
- `709732a` fix(editor): T4 menu bar regression and selection consistency
- Local git identity set in this clone to match project author.
- Pushed to origin 2026-12-15: `6e614ae..4d958d3` fast-forward of `master`.
- Pushed to GitHub 2026-12-16: `6e614ae..aef14a4` (9 commits including T1-T3 work).
- Pushed to GitHub 2026-12-16: `aef14a4..709732a` (T4 editor visual foundation work).
- GitHub token saved in `~/.bashrc` as `GITHUB_TOKEN`; remote `github` URL includes token.

## Fixed bugs (verified with tests/measurements)
- SceneAsset JSON roundtrip discarded `guid`/`parentGuid` (broke hierarchy
  persistence). Fixed in `engine/scene/SceneAssetSerialization.cpp` + new
  `Guid::TryParse` in `engine/scene/Guid.h`. Proven by old-code-fails/new-code-passes
  contrast builds and extended `tests/scene_asset_tests.cpp`.
- Editor saved the scene to disk EVERY FRAME (~60 writes/s) and never flushed on
  shutdown. Fixed in `editor/core/EditorApplication.cpp`: throttled `SaveSceneIfChanged`
  (1s interval + content comparison via new `SceneRepository::BuildSceneJson`), flush on
  shutdown and on project switch. Verified: native determinism/roundtrip/verbatim tests
  (`REPO_SAVE_TESTS_OK`) + idle-editor run where ~3 min produced ZERO writes
  (scene file mtime frozen to the nanosecond across two measurements).
- Logger DEBUG spam (`79fb5ec`): per-frame `LOG_METHOD` traces measured at ~14.3 KB/s
  (50,135,238 B over 3,517 s, DIRECT). Removed 8 hot-path traces (`Scene::Update`,
  `SceneRenderer::Render`, `TransformSystem::Update`, `Window::PumpMessages`/
  `StaticWndProc`/`HandleMessage`, `Dx11Context::BeginFrame`/`EndFrame`) and moved the
  `AssetManager::LoadGltf` trace after the cache-hit return; `SceneRepository::SaveScene`
  trace kept (now rare). Verified: editor session, 125 s with liveness probes
  (process alive at t=30/60/90/120) → log stayed at 155 B (2 startup lines) ≈ 1.2 B/s,
  >1000× less than baseline.
- Uncaught JSON exceptions/UB in user-editable scene & material files (`4d958d3`):
  `engine/scene/SceneAssetSerialization.cpp` (try/catch + `contains()` guards — const
  `operator[]` on a missing key is UB, not an exception, under NDEBUG),
  `src/assets/SceneRepository.cpp` (try/catch; clears outObjects; returns false +
  "Invalid scene file: "), `src/assets/MaterialLibrary.cpp` (try/catch; falls back to
  defaults + returns true, matching the existing parse-failure pattern). Verified: native
  harness `/tmp/opencode/verify/json_robustness_test.cpp` — 16/16 PASS (malformed JSON,
  wrong-typed fields, missing transform keys, happy paths) + MinGW build of both exes.

## Known deferred issues (found in analysis, NOT yet fixed)
1. `engine::ecs::World::DestroyEntity` leaks stale archetype buckets.
2. `Dx11Context::ThrowIfFailed` calls `ExitProcess` — no cleanup path.
3. `docs/ENGINE_ECS_OVERVIEW.md` is stale (describes only the new ECS).
4. ~~`RefreshSceneTree` labels the scene root group "Assets" (misuse).~~ **Fixed in T5** — root group now labeled "Objects".
5. `GetSceneNodeRecordTypeInfo` incomplete.
6. `tests/` has no coverage for `SceneRepository` (legacy scene pipeline); the save-fix
   and JSON-robustness verifications used throwaway harnesses in /tmp/opencode/verify.

## Windows test environment (DIRECT)
The Windows machine already has the full project structure at
`C:\Users\Gamer\Desktop\MLX-Engine\` with:
- `builds\mlx_launcher.exe` — current executable (deploy target).
- `projects\new\scenes\default.scene.json` — default project.
- `assets\`, `shaders\` — runtime content at project root.
- `screenshots\` — place validation screenshots here.
- `builds\log\engine.log` — runtime log.

**Workflow:** Build on Linux → copy `mlx_launcher.exe` + MinGW DLLs to
`builds\` → run from project root (CWD must contain `assets/` and `shaders/`) →
capture screenshot via PowerShell `CopyFromScreen` → validate UI.

**To run:** Use `Start-Process` with `-WorkingDirectory 'C:\Users\Gamer\Desktop\MLX-Engine'`
and pass the absolute project path as argument. The exe resolves `assets/` and
`shaders/` relative to CWD, so running from the project root ensures content is
reachable.

**Screenshot capture:** PowerShell `System.Windows.Forms.Screen` +
`System.Drawing.Bitmap.CopyFromScreen` works. Save to `screenshots\` folder.

## Visual validation techniques (DIRECT)

### Editor UI validation
To validate the editor's visual appearance (menu bar, toolbar, panels, status bar):

1. **Deploy the executable** to Windows:
   ```powershell
   Copy-Item /tmp/opencode/build-mingw/mlx_launcher.exe C:\Users\Gamer\Desktop\MLX-Engine\builds\
   Copy-Item /tmp/opencode/build-mingw/libgcc_s_seh-1.dll C:\Users\Gamer\Desktop\MLX-Engine\builds\
   Copy-Item /tmp/opencode/build-mingw/libstdc++-6.dll C:\Users\Gamer\Desktop\MLX-Engine\builds\
   ```

2. **Run the editor** from project root (CWD must contain `assets/` and `shaders/`):
   ```powershell
   Start-Process -FilePath 'C:\Users\Gamer\Desktop\MLX-Engine\builds\mlx_launcher.exe' -WorkingDirectory 'C:\Users\Gamer\Desktop\MLX-Engine'
   ```

3. **Capture screenshot** using PowerShell:
   ```powershell
   Add-Type -AssemblyName System.Windows.Forms
   Add-Type -AssemblyName System.Drawing
   
   $screen = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
   $bitmap = New-Object System.Drawing.Bitmap($screen.Width, $screen.Height)
   $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
   $graphics.CopyFromScreen($screen.Location, [System.Drawing.Point]::Empty, $screen.Size)
   $bitmap.Save('C:\Users\Gamer\Desktop\MLX-Engine\screenshots\validation_$(Get-Date -Format 'yyyyMMdd_HHmmss').png')
   $graphics.Dispose()
   $bitmap.Dispose()
   ```

4. **Validate UI elements** by examining the screenshot:
   - Menu bar visible at top with 8 categories (File, Edit, Assets, GameObject, Component, Tools, Window, Help)
   - Toolbar below menu bar with real actions (Save, Duplicate, Delete, Move, Rotate, Scale)
   - Status bar at bottom showing FPS, frame time, entity count
   - No overlap between regions (menu/toolbar/status bar vs dockspace)
   - Selection state consistent across Hierarchy, Inspector, and status bar

### Selection consistency check
To validate that selection state is consistent:
1. Select an entity in the Hierarchy panel
2. Capture a screenshot
3. Verify that:
   - The selected entity is highlighted in the Hierarchy panel
   - The Inspector panel shows the selected entity's components
   - The status bar shows the selected entity's name/ID
   - Toolbar actions are enabled for the selected entity

### Save failure notification check
To validate that save failures produce visible ERROR notifications:
1. Make the scene read-only or cause a save failure (e.g., disk full, permission denied)
2. Trigger a save action from the toolbar or menu
3. Capture a screenshot
4. Verify that an ERROR notification is visible in the UI

### Performance validation
To check frame rate and performance:
1. Run the editor and capture multiple screenshots over time
2. Examine the status bar FPS counter
3. Verify that the FPS is stable and within expected range (typically 60 FPS for idle editor)

## Conventions
- Code and comments in English; naming: PascalCase methods, `snake_case_` members
  with trailing underscore, `k`-prefixed constants.
- Keep changes minimal and surgical; do not expand scope without user approval.
- No commits/pushes without explicit user approval; show the diff first.
- Verify by execution when possible; distinguish DIRECT/INFERRED/UNVERIFIED.

## Commit/Push Policy (DIRECT)
- **Quando o usuário solicitar commit/push:** Commitar e dar push no remote `github` 
  (https://github.com/Matkabal/MLX-Engine.git) na branch `master`.
- **Token:** Usar a variável de ambiente `GITHUB_TOKEN` já configurada ou o token
  embutido na URL do remote `github`.
- **Comando padrão:**
  ```bash
  git add <arquivos>
  git commit -m "mensagem"
  git push github master
  ```
- **Exceção:** Se o usuário especificar outro remote ou branch, seguir a instrução.
- **Nota:** O remote `origin` aponta para `/opt/mlxengine/MLX-Engine` (clone local);
  o push padrão é para `github` salvo indicação contrária.