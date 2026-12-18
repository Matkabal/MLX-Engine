# T8 — Engine Hardening

**Estado:** PLANEJADA — T8-01 e T8-02 ACEITAS pelo proprietário em 2026-12-18 (gate G5 fechado; condição: limitação de wrap de geração documentada — já registrada no handoff T8-02). T8-03 execução concluída (EM REVISÃO). Demais subtarefas não iniciadas.  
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
| 3 | [T8-03](tasks/T8-03.md) Coexistência ECS | Alta | EM REVISÃO — [handoff](handoffs/T8-03.md) | T8-01, T8-02 |
| 4 | [T8-04](tasks/T8-04.md) Hierarquias/transformações | Alta | PENDENTE | T8-02, T8-03 |
| 5 | [T8-05](tasks/T8-05.md) Salvamento transacional | Crítica | PENDENTE | T8-01 |
| 6 | [T8-06](tasks/T8-06.md) Carregamento seguro | Alta | PENDENTE | T8-01, T8-05 |
| 7 | [T8-07](tasks/T8-07.md) Dirty state/autosave | Crítica | PENDENTE | T8-05, T8-06 |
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
- **2026-12-18 — T8-03 execução concluída (EM REVISÃO).** F-02 demonstrado por execução (RED nativo EXIT=1: `TEST-002: stale handle passed HasComponent (F-02 defect).`; reprodução adicional com `World.h` do HEAD em `/tmp/opencode/t803-red/red_run.log`) e corrigido com guardes `IsAlive` em `World::{RemoveComponent,GetComponent×2,HasComponent}` (espelhando `AddComponent`, precedente T8-02); matriz de consumidores (REQ-001/TEST-001) e contrato de coexistência documentados no handoff §6; testes TEST-002/TEST-003 adicionados; GREEN nativo EXIT=0 e MinGW/wine EXIT=0; regressão legado intacta (TEST-004). Detalhes em [handoffs/T8-03.md](handoffs/T8-03.md). T8-04 não iniciado (aguardando autorização).

## Conclusão global futura

Somente T8-16 poderá recomendar encerramento, após todos os contratos obrigatórios, testes, builds aplicáveis, gates Windows e riscos residuais estarem registrados. O proprietário aprova o encerramento; o Agente Livre executa uma subtarefa por autorização.
