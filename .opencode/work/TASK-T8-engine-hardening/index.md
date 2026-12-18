# T8 — Engine Hardening

**Estado:** PLANEJADA — T8-01, T8-02, T8-03, T8-05 e T8-06 ACEITAS pelo proprietário em 2026-12-18 (gate G5 fechado; condição de T8-02: limitação de wrap de geração documentada no handoff T8-02; T8-03: riscos residuais §11 preservados e roteados; T8-05/T8-06: aprovadas após rodada complementar de correção e validação no Windows — HEAD `62f6d5b`). T8-03 corrigida em `57bac87` (commit separado, push autorizado ao GitHub; range `246d9f1..57bac87` registrado na sessão do owner para rastreabilidade de HEAD). T8-04 execução concluída (EM REVISÃO); commit/push das alterações aguardando autorização do owner. T8-07 em execução. Demais subtarefas não iniciadas.  
**Baseline documental:** planejamento congelado em `0e43a1b18b581020d4d8c0c32d7476c806d74b9c`; baseline executado por T8-01 em `246d9f1982704882c4c36c74f6c7ce67375d3a1b` (2026-12-18), com alterações locais preexistentes da ED-01 preservadas.  
**Objetivo:** corrigir somente defeitos e riscos técnicos comprovados, preservar a fundação visual da ED-01 e preparar uma base confiável antes do planejamento da T9 (DX12) e da ED-02 (Scene View).

## Escopo e limites

T8 cobre segurança de entidades, persistência e carregamento de cenas, estado do editor, troca de projeto, ingestão glTF, ciclo de vida de recursos, diagnósticos DX11, Logger, testes e manutenção corretiva justificada. Não cobre DX12/Vulkan/RHI, nova Scene View, novo asset pipeline, migração completa de ECS, jobs generalizados nem redesenho visual.

Invariantes da ED-01: Hierarchy à esquerda; Scene View central; Inspector à direita; Project/Console/Tools inferiores; menu, toolbar, status bar, tipografia, notificações, layout persistente/reset layout, seleção, Inspector e comandos existentes permanecem funcionais. Validação gráfica nativa Windows continua um gate separado: Wine/WSL não a substitui.

## Ordem de execução controlada

| Ordem | Subtarefa | Prioridade | Estado | Dependência obrigatória |
|---:|---|---|---|---|
| 1 | [T8-01](tasks/T8-01.md) Baseline e reprodução | Alta | ACEITA — [handoff](handoffs/T8-01.md) | — |
| 2 | [T8-02](tasks/T8-02.md) Segurança ECS legado | Crítica | ACEITA — [handoff](handoffs/T8-02.md) | T8-01 |
| 3 | [T8-03](tasks/T8-03.md) Coexistência ECS | Alta | **ACEITA** — [handoff](handoffs/T8-03.md) | T8-01, T8-02 |
| 4 | [T8-04](tasks/T8-04.md) Hierarquias/transformações | Alta | EM REVISÃO — [handoff](handoffs/T8-04.md) | T8-02, T8-03 |
| 5 | [T8-05](tasks/T8-05.md) Salvamento transacional | Crítica | **ACEITA** — [handoff](handoffs/T8-05.md) | T8-01 |
| 6 | [T8-06](tasks/T8-06.md) Carregamento seguro | Alta | **ACEITA** — [handoff](handoffs/T8-06.md) | T8-01, T8-05 |
| 7 | [T8-07](tasks/T8-07.md) Dirty state/autosave | Crítica | EM EXECUÇÃO | T8-05, T8-06 |
| 8 | [T8-08](tasks/T8-08.md) Troca de projeto | Crítica | PENDENTE | T8-06, T8-07 |
| 9 | [T8-09](tasks/T8-09.md) Importador glTF | Crítica | PENDENTE | T8-01 |
| 10 | [T8-10](tasks/T8-10.md) Cache/ciclo de assets | Média | PENDENTE | T8-09 |
| 11 | [T8-11](tasks/T8-11.md) Erros gráficos DX11 | Alta | PENDENTE | T8-01 |
| 12 | [T8-12](tasks/T8-12.md) Auditoria CPU/GPU | Alta | PENDENTE | T8-10, T8-11 |
| 13 | [T8-13](tasks/T8-13.md) Logger | Alta | PENDENTE | T8-01 |
| 14 | [T8-14](tasks/T8-14.md) Manutenibilidade corretiva | Média | PENDENTE | T8-07, T8-08, T8-11, T8-13 |
| 15 | [T8-15](tasks/T8-15.md) Consolidação de testes | Crítica | PENDENTE | T8-02..T8-14 |
| 16 | [T8-16](tasks/T8-16.md) Validação integrada | Crítica | PENDENTE | T8-01..T8-15 |

Esta ordem reduz regressão e retrabalho porque primeiro fixa a evidência e os invariantes (T8-01), depois as identidades e relações que sustentam a Scene (T8-02..04), em seguida torna persistência e transições transacionais (T8-05..08). A ingestão externa e seus caches vêm antes da auditoria de recursos; diagnósticos gráficos precedem a análise global de ownership. Refatoração só ocorre depois que comportamentos e testes já foram estabilizados. Nenhuma tarefa inicia automaticamente a próxima.

## Navegação

- [Planejamento consolidado](planning.md) · [Orquestração](orchestration.md) · [Auditoria](audit.md) · [Achados](findings.md)
- [Dependências](dependencies.md) · [Aceite global](acceptance-criteria.md) · [Validação](validation-strategy.md)
- [Riscos](risk-register.md) · [Rastreabilidade](traceability.md) · [Modelo de handoff](handoffs/README.md)

## Progresso de execução

- **2026-12-18 — T8-01 concluída (EM REVISÃO).** Baseline registrado; `engine_tests` nativo e build MinGW Release verdes; inventário dos dois ECS confirmado; reprodução segura por harness descartável de F-01, F-03, F-04/F-05 e F-11; reconciliação F-01..F-16 por inspeção; nenhum código de produção alterado (só documentação T8). Detalhes e limitações em [handoffs/T8-01.md](handoffs/T8-01.md).
- **2026-12-18 — T8-02 ACEITA pelo proprietário (G5 fechado).** Condição registrada: limitação de wrap de geração documentada (período medido 4095, [handoffs/T8-02.md](handoffs/T8-02.md)). Guard `IsAlive` em `ComponentSystem::{Has,Get,Remove}`; 10/10 testes nativos EXIT=0; build MinGW Release 15/15 alvos.
- **2026-12-18 — T8-03 ACEITA pelo proprietário (G5 fechado).** Aceite registrado na sessão do owner; riscos residuais preservados e roteados (handoff §11). Commit separado `57bac87` (correção T8-03) e push autorizado ao GitHub; range `246d9f1..57bac87` registrado para rastreabilidade de HEAD (inclui `27daf79` docs ED-01-T7 e `57bac87` fix T8-03). Alteração local preexistente em `editor/core/EditorApplication.cpp` (build marker) preservada sem commit — pendência conhecida e reportada ao owner.
- **2026-12-18 — T8-04 execução concluída (EM REVISÃO).** Execução manual/standalone; contrato `tasks/T8-04.md` como fonte de verdade. `TransformSystem::Update` reescrita em dois passos iterativos (Pass A classificação `Ok`/`Cycle`/`DeadParent` memoizada limitada por nº de nós; Pass B1 fallback local determinístico com diagnóstico ERROR + Pass B2 composição topológica `world = local * parent.world`); `Scene::CreateObject` valida parent antes de alocar (rejeita parent morto/unresolvível com ERROR); testes TEST-001..010 + TEST-CLEAR adicionados em `tests/legacy_ecs_tests.cpp` (+608 linhas); GREEN nativo EXIT=0 (`/tmp/opencode/t804-native5/native-run.log`) e MinGW/wine EXIT=0 (`/tmp/opencode/t804-wine-run/wine-run7.log`); custo O(n + arestas) documentado. Risco residual R1: decisão formal do owner sobre semântica de destruição/reparent (field 35) pendente. Detalhes e limitações em [handoffs/T8-04.md](handoffs/T8-04.md). Commit/push das alterações aguardando autorização do owner; T8-05 não iniciada.
- **2026-12-18 — T8-05 execução concluída (EM REVISÃO).** Execução manual/standalone; contrato `tasks/T8-05.md` como fonte de verdade. `SceneRepository::SaveScene` reescrita com salvamento transacional: arquivo temporário no mesmo diretório, verificação de erros em todas as etapas (create_directories, open, write, flush, close, rename), limpeza segura em falha, mensagens de erro contextuais com caminho e operação. Testes T8-05-TEST-001..008 adicionados em `tests/scene_repository_tests.cpp` cobrindo novo save, overwrite, open fail, write fail, flush/close fail, replace fail, permission e cleanup/original preservado. Implementação atende REQ-001..005 e AC-001..003. Validação de compile/run pendente para ambiente Linux com toolchain documentada. Detalhes e limitações em [handoffs/T8-05.md](handoffs/T8-05.md).
- **2026-12-18 — T8-06 execução concluída (EM REVISÃO).** Execução manual/standalone; contrato `tasks/T8-06.md` como fonte de verdade. `SceneRepository::LoadScene` reescrita com validação completa de schema e carregamento atômico: validação de versão (1/2 suportados), validação de tipos/campos obrigatórios, staging de objetos com swap atômico apenas em sucesso, validação de referências (ids duplicados, parentId inexistente), validação de números finitos, mensagens de erro contextuais por campo. Testes T8-06-TEST-001..008 adicionados em `tests/scene_repository_tests.cpp` cobrindo cena válida, legado, versão desconhecida, JSON truncado, root/objects inválido, tipo/número inválido, referências inválidas e preservação de estado. Implementação atende REQ-001..005 e AC-001..003. Detalhes e limitações em [handoffs/T8-06.md](handoffs/T8-06.md).
- **2026-12-18 — Rodada complementar T8-05/T8-06 (Windows MSVC).** Toolchain: VS 2022 BuildTools 17.14.47 (MSVC 14.44.35207), CMake 4.4.4, generator "Visual Studio 17 2022". Build: `cmake --build build --config Release --target engine_tests --parallel` → SUCCESS. Execução: `engine_tests.exe` em CWD temporário → **EXIT=0 (GREEN)**. Falhas anteriores T8-05-TEST-006/008 corrigidas: (1) `SaveScene` rename error_code preservation + post-rename regular-file check (`src/assets/SceneRepository.cpp`); (2) test fixture sharing-violation fix em TEST-002/008 (`tests/scene_repository_tests.cpp` — escopo de ifstream antes de remove). T8-05 e T8-06 agora verdes nativamente no Windows. Sem commits/pushes (aguardando autorização do owner). T8-07 não iniciada.
- **2026-12-18 — T8-05 e T8-06 ACEITAS pelo proprietário (G5 fechado).** Owner aprovou após rodada complementar de correção e validação no Windows. HEAD atual: `62f6d5b` (fix(assets): Windows rename semantics + test fixture sharing violation). Push realizado: `b6a525a..62f6d5b master -> master`. Riscos residuais preservados (handoff T8-05 §12, handoff T8-06 §12). Encaminhado para T8-15: cobertura complementar de falhas reais de I/O dos testes T8-05-TEST-004, TEST-005 e TEST-007; verificação das garantias e da semântica de falha após o rename. T8-07 iniciada.

## Conclusão global futura

Somente T8-16 poderá recomendar encerramento, após todos os contratos obrigatórios, testes, builds aplicáveis, gates Windows e riscos residuais estarem registrados. O proprietário aprova o encerramento; o Agente Livre executa uma subtarefa por autorização.
