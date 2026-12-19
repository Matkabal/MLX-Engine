# Matriz de rastreabilidade

> Nota T8-01 (2026-12-18): a coluna "Estado" abaixo refere-se ao **contrato de correção** de cada achado (T8-02..T8-16), que segue `PENDENTE` — T8-01 não inicia nenhuma correção. O estado de execução da **auditoria** de cada achado (classificação T8-01, reprodução por harness) está na seção "Resultados T8-01" no fim deste arquivo.

| Achado | Contrato | Requisito principal | Teste principal | Aceite | Estado |
|---|---|---|---|---|---|
| F-01 | T8-02 | T8-02-REQ-001..004 | T8-02-TEST-001..008 | T8-02-AC-001..004 | ACEITA — guard `IsAlive` em Has/Get/Remove; 10/10 testes nativos; baseline negativo confirmado; ver handoff T8-02 |
| F-02 | T8-03 | T8-03-REQ-001..003 | T8-03-TEST-001..004 | T8-03-AC-001..003 | **ACEITA** — owner aprovou em 2026-12-18; RED→GREEN demonstrados; commit `57bac87` (push range `246d9f1..57bac87` registrado); riscos residuais §11 preservados; ver handoff T8-03 |
| F-03 | T8-04 | T8-04-REQ-001..004 | T8-04-TEST-001..010 | T8-04-AC-001..003 | EM REVISÃO — execução concluída; TransformSystem dois passos iterativos + Scene::CreateObject valida parent; GREEN nativo + MinGW/wine EXIT=0; ver handoff T8-04 |
| F-04 | T8-05 | T8-05-REQ-001..005 | T8-05-TEST-001..008 | T8-05-AC-001..003 | **ACEITA** — owner aprovou em 2026-12-18; SaveScene transacional com temp file + verificação I/O + cleanup; **correções Windows aplicadas (rodada complementar 2026-12-18):** error_code preservation no rename failure, post-rename regular-file check, test fixture sharing-violation fix (TEST-002/008); GREEN nativo Windows MSVC EXIT=0; HEAD `62f6d5b`; ver handoff T8-05 |
| F-05 | T8-06 | T8-06-REQ-001..005 | T8-06-TEST-001..008 | T8-06-AC-001..003 | **ACEITA** — owner aprovou em 2026-12-18; LoadScene com validação completa (schema/version/tipos/referências) + staging atômico + compatibilidade legada; testes T8-06-TEST-001..008; GREEN nativo Windows MSVC EXIT=0 (rodada complementar 2026-12-18); HEAD `62f6d5b`; ver handoff T8-06 |
| F-06 | T8-07/T8-08 | T8-07-REQ-001..004; T8-08-REQ-001..005 | T8-07-TEST-001..010; T8-08-TEST-001..012 (rodada 1 — **INVALIDADOS**; reescritos na rodada corretiva + TEST-010 adicionado na 1ª revisão final + TEST-011/012 adicionados na 2ª revisão direcionada) | T8-07-AC-001..003; T8-08-AC-001..003 | **T8-07 ACEITA** — owner aprovou em 2026-12-18; dirty state separado de I/O; Inspector callback para mutações; cena carregada fica limpa; regressões corrigidas (DEFECT-1/DEFECT-2); testes T8-07-TEST-001..010; GREEN Windows MSVC EXIT=0; commit `3a0f665`. **T8-08 REABERTA** em 2026-12-18 — revisão final concluiu G3 falho e G4 falho. Evidência da rodada 1 (commit `229f83a`) **não comprova** T8-08: os testes não exercise a implementação (DEFECT-T8-08-01) e `mlx_editor` não é linkado em `engine_tests`, tornando o código inalcanceável (DEFECT-T8-08-02). REQ-004/AC-001 **não** atendidos: `Clear()` destrutivo precede operações falíveis restantes (DEFECT-T8-08-03). `OnReturnToProjectBrowser` é código morto sem call site (DEFECT-T8-08-04). **Rodada corretiva CONCLUÍDA (2026-12-18):** os quatro defeitos corrigidos — coordinator extraído para `engine/core/ProjectSwitchCoordinator.*` (linkável via `mlx_core`), testes reescritos exercitam a lógica real, RED/GREEN demonstrado por execução (RED EXIT=1 / GREEN EXIT=0); limites transacionais documentados. **1ª revisão final direcionada ao DEFECT-T8-08-03 (2026-12-18):** inspeção do fluxo real identificou violação remanescente (`Clear()` destrutivo antes de `LoadScene` falível no `commitSwitch`); corrigida com ordem load-first + regressão real `T8-08-TEST-010` (exercita `SceneManager::LoadScene` real; RED/GREEN demonstrado, restore por hash). **2ª revisão direcionada ao DEFECT-T8-08-03 — correção estrutural (2026-12-18):** o owner apontou cenário meio-trocado remanescente (LoadScene sucesso destrói cena anterior; `OpenProject` falível depois). Correção estrutural: `ProjectManager::AdoptPreparedProject` (infalível) + função real de commit `core::CommitProjectSwitchState` (`engine/core/ProjectSwitchCommit.h`) compartilhada por produção e testes; regressões reais `T8-08-TEST-011/012` (falha preserva cena+projeto; sucesso adota) exercitam a implementação real; RED (adot-before-load ⇒ TEST-011 falha, EXIT=1, restore por hash) / GREEN EXIT=0; solução completa MSVC `FULL_BUILD_EXIT=0`. G0–G4 verificados; **G5 fechado — T8-08 ACEITA pelo owner em 2026-12-18** (rodada corretiva + 1ª revisão final load-first + 2ª revisão estrutural aprovadas). Limitações transacionais e riscos residuais preservados (handoff §17–§19); nenhum commit/push nesta rodada — alterações no working tree (HEAD `229f83a`) aguardando autorização do owner. Ver [findings.md](findings.md) seção "Reabertura T8-08" e [handoffs/T8-08.md](handoffs/T8-08.md) §18 e §19 |
| F-07 | T8-09 | T8-09-REQ-001..005 | T8-09-TEST-001..027 | T8-09-AC-001..003 | **ACEITA** — owner aprovou em 2026-12-18 (gate G5 fechado). Rodada de revisão técnica corretiva concluída: 5 pontos de revisão endereçados (bufferView boundary, per-primitive index validation, component-wise path prefix, valid model compatibility, staging invariant multi-mesh). 27 testes T8-09 GREEN (EXIT=0). Correções: `AccessorRangeFitsInBufferView` + chamadas em 3 readers; comparação componente a componente em `TryResolveLocalImagePath`. Evidência RED/GREEN com 3 mutações controladas. Ver [handoffs/T8-09.md](handoffs/T8-09.md) e [handoffs/T8-09-FINAL-REPORT.md](handoffs/T8-09-FINAL-REPORT.md) |
| F-08 | T8-10 | T8-10-REQ-001..004 | T8-10-TEST-001..005 | T8-10-AC-001..003 | **ACEITA** — owner aprovou em 2026-12-18 (gate G5 fechado). Canonicalização lexical (`weakly_canonical`) na chave do cache; política Windows documentada; 5 testes GREEN (EXIT=0); RED→GREEN demonstrado. Riscos residuais (crescimento do cache, case-sensitivity, sem invalidação em project switch) encaminhados para T8-12. Ver handoff T8-10 |
| F-09 | T8-11 | T8-11-REQ-001..003 | T8-11-TEST-001..005 | T8-11-AC-001..003 | PENDENTE |
| F-10 | T8-12 | T8-12-REQ-001..003 | T8-12-TEST-001..005 | T8-12-AC-001..003 | PENDENTE |
| F-11 | T8-13 | T8-13-REQ-001..004 | T8-13-TEST-001..008 | T8-13-AC-001..003 | PENDENTE |
| F-12 | T8-14 | T8-14-REQ-001..003 | T8-14-TEST-001..004 | T8-14-AC-001..003 | PENDENTE |
| F-13/F-14/F-15/F-16 | T8-15/T8-16 | T8-15/16-REQ | T8-15/16-TEST | T8-15/16-AC | PENDENTE |

Handoffs futuros devem acrescentar links para evidências, comando, commit e estado sem alterar a classificação histórica deste planejamento.

## Resultados T8-01 (auditoria — 2026-12-18)

Auditoria T8-01 executada; resultados por F-ID com evidência datada e comandos em [handoffs/T8-01.md](handoffs/T8-01.md). Legenda: **REPROD** = reproduzido por execução de harness descartável; **INSP** = confirmado por inspeção DIRECT (código lido); **HIP** = hipótese mantida; **CORR** = já corrigido; **MARCO** = marco futuro.

| Achado | Resultado T8-01 | Harness/evidência | Observação |
|---|---|---|---|
| F-01 | REPROD | `/tmp/opencode/verify/t8-01/f01_legacy_ecs.cpp` (F01_EXIT=0) | Stale handle aceito por Has/Get/Remove; Remove via handle obsoleto destrói componente de a2. |
| F-02 | INSP | `engine/ecs/World.{h,cpp}` | Sem execução (escopo T8-03); World exercitado só por testes. |
| F-03 | REPROD (parcial) + UNVERIFIED | `f03_transform_cycle.cpp` (F03_EXIT=0) | Ciclo e parent inválido reproduzidos; recursão sem limite classificada por inspeção (não executada). |
| F-04 | REPROD | `f04_f05_scene_repo.cpp` (F04F05_EXIT=0) | `SaveScene('/dev/full')` retorna true; fixture validada (probe + shell). |
| F-05 | REPROD | `f04_f05_scene_repo.cpp` (F04F05_EXIT=0) | JSON sem `objects` ⇒ true com size=0; mesh sem asset path descartada. |
| F-06 | INSP | `EditorApplication.cpp:241` etc. | Sem UI/display aqui; código atual confirmado por inspeção. |
| F-07 | INSP | `GltfLoader.cpp:68-199` | Sem glTF malicioso nesta tarefa (escopo T8-09). |
| F-08 | REPROD (T8-10) | `tests/asset_manager_tests.cpp` (T8-10-TEST-001, RED EXIT=1 → GREEN EXIT=0) | Reproduzido e corrigido em T8-10; ver handoff T8-10. |
| F-09 | INSP | `Dx11Context.cpp:219`, `Dx11Renderer.cpp:737`, `Dx11ShaderProgram.cpp:129/167/196` | Sem execução DX11 (Windows); código confirmado por inspeção. |
| F-10 | HIP | matriz de ownership pendente | Exige ferramentas reais (T8-12). |
| F-11 | REPROD | `f11_logger_deadlock.cpp` (F11_EXIT=124, timeout 3s) | Deadlock provado: observer reentrante bloqueia; `MAIN-RETURNED` nunca impresso. |
| F-12 | DÉBITO | — | Inalterado; T8-14. |
| F-13 | CORR | `EditorApplication.cpp:857-890` | Guard `>=64x64` presente no HEAD (inspeção DIRECT). |
| F-14 | CORR | ED-01 | Regressão na T8-15. |
| F-15 | LIMITAÇÃO | `engine_tests` baseline verde | Cobertura concentrada em novo ECS + SceneAsset. |
| F-16 | MARCO | inventário T9 | Sem ação em T8-01. |
