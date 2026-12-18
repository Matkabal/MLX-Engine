# Auditoria de planejamento — T8

## Método e alcance

Inspeção estática do worktree atual em `/opt/test/MLX-Engine`, baseline Git `0e43a1b`, documentação/handoffs ED-01, `AGENTS.md`, CMake e testes. Nenhum código, build, shader, configuração, executável, commit ou push foi alterado/executado para esta auditoria. Linhas são aproximadas e devem ser reconfirmadas por T8-01 antes de qualquer mudança.

## Fontes consultadas

- `AGENTS.md` (arquitetura, comandos e validações diretas anteriores).
- `.opencode/work/TASK-ED01-editor-visual-foundation/{index,orchestration,tasks,handoffs}`.
- `include/ecs/ComponentSystem.h`, `src/ecs/EntityManager.cpp`, `engine/ecs/{World.h,World.cpp}`.
- `src/scene/systems/TransformSystem.cpp`; `src/assets/{SceneRepository,GltfLoader,AssetManager}.cpp`.
- `editor/core/EditorApplication.cpp`; `src/core/Logger.cpp`; `src/renderer/{Dx11Context,Dx11Renderer,Dx11ShaderProgram}.cpp`; `CMakeLists.txt`; `tests/`.

## Fontes indisponíveis

Não foram localizados em `/opt/test` os arquivos exatos `MLX_ENGINE_EVOLUTION_ROADMAP.md`, `MLX_EDITOR_EVOLUTION_ROADMAP.md` e `guia_operacional_harness.md`. Não foram inferidos conteúdos para eles.

## Reconciliação ED-01/T7

Já corrigidos e fora de reimplementação: round-trip de GUID/parent GUID; JSON malformado em `SceneAssetSerialization`/`SceneRepository`/`MaterialLibrary`; gravação contínua por frame; flush de encerramento então existente; spam de logs hot path; dockspace, target off-screen e viewport zero; layout/persistência/fontes da ED-01. A validação gráfica nativa Windows permanece pendente de evidência Windows, não é substituída pelo smoke Wine. Alterações locais não commitadas no `EditorApplication.cpp` e documentos ED-01 são pré-existentes e devem ser preservadas.

## Resultado

Foram identificados 8 defeitos com evidência estática, 2 riscos técnicos fundamentados, 1 hipótese que exige investigação, 1 débito técnico, 2 problemas já corrigidos, 1 limitação de validação e 1 item de marco futuro. O inventário, classificação e vínculos estão em [findings.md](findings.md). A revisão não declara vazamentos, races ou regressões gráficas sem reprodução.
