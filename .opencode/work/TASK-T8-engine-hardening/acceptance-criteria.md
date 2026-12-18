# Critérios globais de aceite — T8

| ID | Critério verificável | Evidência mínima |
|---|---|---|
| T8-G-AC-01 | Todas as T8-01..T8-16 estão ACEITAS ou formalmente bloqueadas/adiadas pelo proprietário. | Orquestração e handoffs reais. |
| T8-G-AC-02 | Entidades obsoletas não acessam/removem componentes e hierarquias inválidas não produzem mundo inconsistente. | Testes de geração, clear, ciclo, reparent e destruição. |
| T8-G-AC-03 | Falha de save/load/switch preserva estado e dados anteriores; sucesso é confirmado por I/O e conteúdo. | Testes controlados e logs. |
| T8-G-AC-04 | glTF malformado não causa leitura fora de limites ou alteração parcial do resultado. | Fixtures determinísticas negativas/positivas. |
| T8-G-AC-05 | Erros DX11 relevantes são diagnosticáveis, HRESULTs críticos tratados e recursos parcialmente criados liberados conforme escopo. | Builds, análise, logs e gate Windows. |
| T8-G-AC-06 | Logger não deadlocka em callback reentrante; comportamento/ordem definidos e testados. | Testes concorrentes com timeout. |
| T8-G-AC-07 | Testes por subtarefa e regressões consolidadas passam; warnings/limitações são registrados. | Comandos, exit codes, ambiente. |
| T8-G-AC-08 | Editor e runtime preservam independência, layout ED-01 e comportamento válido; validação gráfica Windows é explicitamente concluída ou bloqueada. | Build/testes/smoke/evidência visual nativa. |
| T8-G-AC-09 | Riscos e achados têm tratamento, justificativa de adiamento ou aceitação formal; nenhuma métrica é inventada. | `traceability.md`, riscos e relatório T8-16. |

Compilação não é prova funcional. Critérios pendentes não recebem status aprovado por inferência.
