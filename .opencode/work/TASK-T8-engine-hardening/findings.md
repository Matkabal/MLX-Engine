# Achados da auditoria T8

| ID | Classe | Sev. | Evidência atual | Destino |
|---|---|---|---|---|
| F-01 | Defeito confirmado por inspeção | Crítica | `ComponentSystem::{Has,Get,Remove}` consulta `sparse_` por índice sem `IsAlive`; slot reutilizado pode expor componente de geração anterior. | T8-02 — **CONCLUÍDO (T8-02)**: guard `IsAlive` adicionado em Has/Get/Remove; 10/10 testes nativos EXIT=0; baseline negativo por overlay limpo; ver [handoffs/T8-02.md](handoffs/T8-02.md) |
| F-02 | Risco técnico fundamentado | Alta | `engine::ecs::World::{RemoveComponent,GetComponent,HasComponent}` não valida `IsAlive`; World é usado por testes, coexistência precisa de contrato explícito. | T8-03 — **ACEITA** pelo owner em 2026-12-18 (commit `57bac87`; push range `246d9f1..57bac87` registrado pelo owner). Divergência demonstrada por execução (RED EXIT=1, reproduzida com HEAD em `/tmp/opencode/t803-red/red_run.log`); guardes `IsAlive` adicionados; matriz de consumidores + contrato de coexistência documentados; GREEN nativo e MinGW EXIT=0; riscos residuais preservados/roteados ([handoffs/T8-03.md](handoffs/T8-03.md) §11). |
| F-03 | Defeito confirmado por inspeção | Alta | `TransformSystem::Update` trata ciclo retornando matriz local no nó detectado; parent inexistente/obsoleto é silenciosamente local; recursão não tem limite. | T8-04 — **EXECUÇÃO CONCLUÍDA** (EM REVISÃO): `TransformSystem::Update` reescrita em dois passos iterativos com classificação `Cycle`/`DeadParent` + diagnóstico ERROR; `Scene::CreateObject` valida parent antes de alocar; testes TEST-001..010 + TEST-CLEAR; GREEN nativo e MinGW/wine EXIT=0; ver [handoffs/T8-04.md](handoffs/T8-04.md). |
| F-04 | Defeito confirmado por inspeção | Crítica | `SceneRepository::SaveScene` abre destino diretamente, ignora erro de `create_directories`, `out`/flush/close; retorno pode ser verdadeiro após I/O falhar. | T8-05 — **ACEITA** pelo owner em 2026-12-18 (G5 fechado). SaveScene reescrita com salvamento transacional (temp file + verificação I/O completa + cleanup); testes T8-05-TEST-001..008 adicionados; correções Windows (error_code preservation + post-rename check + test fixture sharing violation) aplicadas; GREEN nativo Windows MSVC EXIT=0 (2026-12-18, rodada complementar); HEAD `62f6d5b`; ver [handoffs/T8-05.md](handoffs/T8-05.md). |
| F-05 | Defeito confirmado por inspeção | Alta | `LoadScene` limpa `outObjects` antes do parse, aceita ausência de `objects`/versão e ignora mesh inválida; não há commit transacional. | T8-06 — **ACEITA** pelo owner em 2026-12-18 (G5 fechado). LoadScene reescrita com validação completa (schema/version/tipos/referências) + staging atômico + compatibilidade legada + diagnósticos contextuais; testes T8-06-TEST-001..008 adicionados; GREEN nativo Windows MSVC EXIT=0 (2026-12-18, rodada complementar); HEAD `62f6d5b`; ver [handoffs/T8-06.md](handoffs/T8-06.md). |
| F-06 | Defeito confirmado por inspeção | Crítica | `EditorApplication.cpp` atribui `ctx.sceneDirty = SaveSceneIfChanged()` durante atualização de UI; retorno significa gravação, não alteração pendente. Switch/return chama save e pode limpar/abrir sem confirmar sucesso. | T8-07, T8-08 |
| F-07 | Defeito confirmado por inspeção | Crítica | `GltfLoader::GetAccessorView` valida offset inicial mas não extensão `count/stride/element`; leituras posteriores usam `reinterpret_cast` e aritmética sem limite total. | T8-09 |
| F-08 | Risco técnico fundamentado | Média | `AssetManager::LoadGltf` usa `assetPath` textual como cache key; equivalentes podem duplicar e não há política documentada de invalidação na troca de projeto. | T8-10 |
| F-09 | Defeito confirmado por inspeção | Alta | `Dx11Context::EndFrame` ignora HRESULT de `Present`; `ThrowIfFailed` em Context/Renderer/Shader usa `ExitProcess`, impedindo cleanup/controlado. | T8-11 |
| F-10 | Hipótese que exige investigação | Alta | ownership CPU/GPU é majoritariamente `ComPtr`/smart pointer, mas criação parcial, resize, cache de renderer e shutdown requerem matriz de ownership e ferramentas reais. | T8-12 |
| F-11 | Defeito confirmado por inspeção | Alta | `Logger::Log` chama `observer_` enquanto `mutex_` está bloqueado; callback reentrante chama Logger e pode deadlock. Flush por entrada é custo potencial, não defeito isolado. | T8-13 |
| F-12 | Débito técnico | Média | `EditorApplication` concentra frame/UI/estado/salvamento/switch; extração só é justificável após correções funcionais. | T8-14 |
| F-13 | Problema já corrigido | — | `ApplyViewportLayout` (EditorApplication.cpp) com guard de retângulo degenerado (>=64x64); correção presente no HEAD. Não reabrir sem regressão. | T8-16 validação |
| F-14 | Problema já corrigido | — | Persistência GUID/hierarquia SceneAsset e robustez JSON foram validadas pela ED-01. | T8-15 regressão |
| F-15 | Limitação de validação | Média | testes versionados cobrem principalmente `engine::ecs::World` e `SceneAsset`; pipeline legado, DX11 e UI dependem de novos testes/gates Windows. | T8-15 |
| F-16 | Marco futuro | — | Acoplamentos DX11 (`Dx11Context`, `Dx11Renderer`, `IRenderContext`, ImGui HWND/immediate context) devem ser inventariados para T9, sem criar RHI agora. | T8-11/12/14 |

Nenhuma hipótese é apresentada como defeito confirmado. F-01, F-04, F-06, F-07, F-09 e F-11 exigem prioridade alta/crítica por poderem causar estado incorreto, perda de dados, leitura fora de limites, encerramento abrupto ou deadlock.

## Classificação T8-01 (2026-12-18) — reprodução segura por achado

Classificação atual dos achados após inspeção do código em `246d9f1` e execução de harnesses descartáveis em `/tmp/opencode/verify/t8-01/` (nenhum código/projeto mutado). Classes: **CONFIRMADO/REPRODUZIDO** (executado com saída), **CONFIRMADO/INSPEÇÃO** (código lido, comportamento não executado), **HIPÓTESE** (exige investigação), **JÁ CORRIGIDO**, **MARCO FUTURO**. Evidências, comandos, CWD e exit codes: [handoffs/T8-01.md](handoffs/T8-01.md).

| ID | Classificação T8-01 | Resultado da reprodução |
|---|---|---|
| F-01 | CONFIRMADO/REPRODUZIDO | Reproduzido (harness `f01_legacy_ecs.cpp`, F01_EXIT=0): handle obsoleto g1 aceito por `ComponentSystem::Has/Get/Remove`; `Get(a)->value=777` lê componente de a2 e `Remove(a)` destrói o componente de a2. |
| F-02 | CONFIRMADO/REPRODUZIDO (T8-03) | Reproduzido em T8-03 (RED nativo EXIT=1: `TEST-002: stale handle passed HasComponent (F-02 defect).`; reprodução adicional com `World.h` do HEAD em `/tmp/opencode/t803-red/red_run.log`). Corrigido com guardes `IsAlive` em `World::{RemoveComponent,GetComponent×2,HasComponent}`; GREEN nativo + MinGW/wine EXIT=0; ver [handoffs/T8-03.md](handoffs/T8-03.md). |
| F-03 | CONFIRMADO/REPRODUZIDO (parcial) + UNVERIFIED (recursão) | Reproduzido (harness `f03_transform_cycle.cpp`, F03_EXIT=0): ciclo a↔b composto silenciosamente com world inconsistente (`a.world=(2,2)` vs local `(1,0)`); parent inexistente (índice 1000) cai em root silenciosamente, sem diagnóstico. Recursão sem limite NÃO executada (risco de estouro de pilha); classificação por inspeção DIRECT do código, comportamento UNVERIFIED. |
| F-04 | CONFIRMADO/REPRODUZIDO | Reproduzido (harness `f04_f05_scene_repo.cpp`, F04F05_EXIT=0): `SaveScene('/dev/full', ...)` retorna `true` com `error=''` apesar de escrita impossível; fixture `/dev/full` validada por probe e shell (`echo > /dev/full` ⇒ I/O error). |
| F-05 | CONFIRMADO/REPRODUZIDO | Reproduzido (mesmo harness): JSON sem chave `objects` retorna `true` com `outObjects.size=0`; mesh sem asset path é silenciosamente descartada (`size=0`). |
| F-06 | CONFIRMADO/INSPEÇÃO | Não reproduzível por execução sem UI/display; código atual confirmado por inspeção DIRECT: `ctx.sceneDirty = SaveSceneIfChanged()` (EditorApplication.cpp:241 etc.) atribui resultado de gravação como dirty; switch/return salva sem confirmar sucesso. |
| F-07 | CONFIRMADO/INSPEÇÃO | Não reproduzido (corpo de glTF malicioso fora do escopo seguro desta tarefa); inspeção DIRECT: `GltfLoader::GetAccessorView` valida offset inicial sem limites de `count/stride/element`; leituras via `reinterpret_cast` + aritmética sem verificação total. |
| F-08 | HIPÓTESE | Mantida como hipótese (sem reprodução); inspeção DIRECT: cache key textual `assetPath` em `AssetManager::LoadGltf`; sem política documentada de invalidação na troca de projeto. |
| F-09 | CONFIRMADO/INSPEÇÃO | Não reproduzível por execução (DX11/Windows); inspeção DIRECT: HRESULT de `Present` ignorado (`swapChain_->Present(1,0)` sem checagem); `ExitProcess` em `Dx11Context.cpp:219`, `Dx11Renderer.cpp:737`, `Dx11ShaderProgram.cpp:129/167/196`. |
| F-10 | HIPÓTESE | Mantida como hipótese; matriz de ownership CPU/GPU e ferramentas reais exigem T8-12. Inspeção parcial: majoritariamente `ComPtr`/smart pointers. |
| F-11 | CONFIRMADO/REPRODUZIDO | Reproduzido (harness `f11_logger_deadlock.cpp`, F11_EXIT=124 em timeout 3s): observer invocado dentro do `Log` reentrante bloqueou; `MAIN-RETURNED` nunca impresso ⇒ deadlock provado por execução. |
| F-12 | DÉBITO TÉCNICO | Inalterado; extração de responsabilidade só após correções funcionais (T8-14). |
| F-13 | JÁ CORRIGIDO (confirmado) | Inspeção DIRECT: `ApplyViewportLayout` (EditorApplication.cpp:857-890) com guard `nodeW >= 64 && nodeH >= 64` — correção presente no HEAD. Não reabrir sem regressão. |
| F-14 | JÁ CORRIGIDO | Mantido; validação de regressão na T8-15. |
| F-15 | LIMITAÇÃO DE VALIDAÇÃO | Reforçada por T8-01: cobertura de `engine_tests` concentra-se em `engine::ecs::World` e `SceneAsset`; pipeline legado e DX11/UI exigem novos testes/gates Windows (T8-15). |
| F-16 | MARCO FUTURO | Mantido como inventário para T9; nenhuma ação nesta tarefa. |

### Invariantes não regressivos definidos por T8-01 (REQ-004)

1. `editor/core/EditorApplication.cpp`: apenas a linha de build marker (75) difere do HEAD (pré-existente da ED-01); layout Hierarchy/Scene View/Inspector/panels, dockspace e comandos existentes intocados.
2. CMake/`CMakeLists.txt`, shaders e `assets/` inalterados por T8; builds MinGW Release reproduzíveis com a toolchain documentada.
3. `engine_tests` e `SceneAsset` (GUID/hierarquia) permanecem verdes (baseline 2026-12-18).
4. ECS legado e novo permanecem separados (pitfall 1 do `AGENTS.md`); nenhum código de produção foi alterado por T8-01.
5. Worktree e alterações preexistentes da ED-01 preservadas (sem reset/clean); diffs de T8 limitados a documentação T8.
