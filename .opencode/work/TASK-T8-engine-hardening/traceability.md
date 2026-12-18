# Matriz de rastreabilidade

> Nota T8-01 (2026-12-18): a coluna "Estado" abaixo refere-se ao **contrato de correção** de cada achado (T8-02..T8-16), que segue `PENDENTE` — T8-01 não inicia nenhuma correção. O estado de execução da **auditoria** de cada achado (classificação T8-01, reprodução por harness) está na seção "Resultados T8-01" no fim deste arquivo.

| Achado | Contrato | Requisito principal | Teste principal | Aceite | Estado |
|---|---|---|---|---|---|
| F-01 | T8-02 | T8-02-REQ-001..004 | T8-02-TEST-001..008 | T8-02-AC-001..004 | ACEITA — guard `IsAlive` em Has/Get/Remove; 10/10 testes nativos; baseline negativo confirmado; ver handoff T8-02 |
| F-02 | T8-03 | T8-03-REQ-001..003 | T8-03-TEST-001..004 | T8-03-AC-001..003 | **ACEITA** — owner aprovou em 2026-12-18; RED→GREEN demonstrados; commit `57bac87` (push range `246d9f1..57bac87` registrado); riscos residuais §11 preservados; ver handoff T8-03 |
| F-03 | T8-04 | T8-04-REQ-001..004 | T8-04-TEST-001..010 | T8-04-AC-001..003 | EM REVISÃO — execução concluída; TransformSystem dois passos iterativos + Scene::CreateObject valida parent; GREEN nativo + MinGW/wine EXIT=0; ver handoff T8-04 |
| F-04 | T8-05 | T8-05-REQ-001..005 | T8-05-TEST-001..008 | T8-05-AC-001..003 | **ACEITA** — owner aprovou em 2026-12-18; SaveScene transacional com temp file + verificação I/O + cleanup; **correções Windows aplicadas (rodada complementar 2026-12-18):** error_code preservation no rename failure, post-rename regular-file check, test fixture sharing-violation fix (TEST-002/008); GREEN nativo Windows MSVC EXIT=0; HEAD `62f6d5b`; ver handoff T8-05 |
| F-05 | T8-06 | T8-06-REQ-001..005 | T8-06-TEST-001..008 | T8-06-AC-001..003 | **ACEITA** — owner aprovou em 2026-12-18; LoadScene com validação completa (schema/version/tipos/referências) + staging atômico + compatibilidade legada; testes T8-06-TEST-001..008; GREEN nativo Windows MSVC EXIT=0 (rodada complementar 2026-12-18); HEAD `62f6d5b`; ver handoff T8-06 |
| F-06 | T8-07/T8-08 | T8-07-REQ-001..004; T8-08-REQ-001..005 | T8-07-TEST-001..010; T8-08-TEST-001..009 | T8-07-AC-001..003; T8-08-AC-001..003 | **T8-07 ACEITA** — owner aprovou em 2026-12-18; dirty state separado de I/O; Inspector callback para mutações; cena carregada fica limpa; regressões corrigidas (DEFECT-1/DEFECT-2); testes T8-07-TEST-001..010; GREEN Windows MSVC EXIT=0; commit `3a0f665`. **T8-08 EXECUÇÃO CONCLUÍDA** (EM REVISÃO) — two-phase prepare/commit para troca de projeto; save failure aborta switch; validação de destino em staging; preservação completa em falha; testes T8-08-TEST-001..009; GREEN Windows MSVC EXIT=0; ver handoff T8-08 |
| F-07 | T8-09 | T8-09-REQ-001..004 | T8-09-TEST-001..012 | T8-09-AC-001..003 | PENDENTE |
| F-08 | T8-10 | T8-10-REQ-001..003 | T8-10-TEST-001..005 | T8-10-AC-001..003 | PENDENTE |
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
| F-08 | HIP | `AssetManager.cpp` (inspeção) | Sem reprodução; hipótese mantida para T8-10. |
| F-09 | INSP | `Dx11Context.cpp:219`, `Dx11Renderer.cpp:737`, `Dx11ShaderProgram.cpp:129/167/196` | Sem execução DX11 (Windows); código confirmado por inspeção. |
| F-10 | HIP | matriz de ownership pendente | Exige ferramentas reais (T8-12). |
| F-11 | REPROD | `f11_logger_deadlock.cpp` (F11_EXIT=124, timeout 3s) | Deadlock provado: observer reentrante bloqueia; `MAIN-RETURNED` nunca impresso. |
| F-12 | DÉBITO | — | Inalterado; T8-14. |
| F-13 | CORR | `EditorApplication.cpp:857-890` | Guard `>=64x64` presente no HEAD (inspeção DIRECT). |
| F-14 | CORR | ED-01 | Regressão na T8-15. |
| F-15 | LIMITAÇÃO | `engine_tests` baseline verde | Cobertura concentrada em novo ECS + SceneAsset. |
| F-16 | MARCO | inventário T9 | Sem ação em T8-01. |
