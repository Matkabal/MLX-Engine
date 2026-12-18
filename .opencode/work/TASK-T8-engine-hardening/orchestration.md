# Orquestração controlada — T8

## Regra central

Execução manual, sequencial e individual. O proprietário autoriza a próxima tarefa; o Agente Livre não avança por inferência. Antes de qualquer trabalho: ler `index.md`, `planning.md`, este arquivo, contrato, dependências e handoffs; registrar baseline e estado Git; verificar se a tarefa está PENDENTE e suas pré-condições estão satisfeitas.

## Estados permitidos

`PENDENTE` → `EM EXECUÇÃO` → `EM REVISÃO` → `ACEITA` ou `BLOQUEADA`. Uma regressão comprovada move a tarefa para `REABERTA` com causa, evidência e impacto. `ACEITA` requer todos os critérios objetivos e handoff factual; não é sinônimo de build verde.

## Gates comuns

| Gate | Exigência |
|---|---|
| G0 | baseline e escopo confirmados; nenhuma alteração fora do contrato |
| G1 | reprodução ou justificativa técnica da impossibilidade |
| G2 | mudança mínima revisada, invariantes preservados |
| G3 | testes da tarefa e regressões relacionadas com códigos de saída registrados |
| G4 | handoff completo; critérios rastreáveis; riscos residuais explícitos |
| G5 | aprovação do proprietário/reviewer antes da próxima tarefa |

## Regras operacionais

- Novos defeitos: registrar em `findings.md`, classificar, vincular a contrato existente ou propor nova tarefa; não ampliar escopo silenciosamente.
- Falhas de teste: preservar saída, não remover/enfraquecer teste, isolar causa; bloquear quando ultrapassar o escopo.
- Handoff: produzir somente após evidência real e no formato de `handoffs/README.md`; não criar handoffs de tarefas futuras.
- Progresso: atualizar esta documentação e a matriz de rastreabilidade apenas com fatos; nenhum contrato congelado deve ser reescrito retroativamente.
- Reabertura: requer defeito reproduzível ou critério não satisfeito e deve declarar o gate que falhou.
- Encerramento: T8-16 verifica todos os estados, não assume aceitação de tarefas sem evidência.

## Entregáveis por tarefa

Cada tarefa entrega somente suas alterações autorizadas, testes, evidências e um handoff. T8-01 entrega baseline; T8-15 cobertura consolidada; T8-16 relatório integrado. Handoffs esperados constam em cada contrato e são dependência de leitura, não artefato fictício atual.
