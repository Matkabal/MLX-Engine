# Registro de riscos — T8

| ID | Risco | Prob. | Impacto | Mitigação / dono | Bloqueio / residual |
|---|---|---|---|---|---|
| R-01 | Correção de geração quebra consumidores do ECS legado. | Média | Alto | T8-02: mapear consumidores, testes e compatibilidade. | Bloqueia merge se cena/editor falhar. |
| R-02 | Transação de save falha em particularidades Windows/arquivo bloqueado. | Média | Crítico | T8-05: temporário mesmo volume, testes de erro, sem prometer power-loss safety. | Gate Windows residual. |
| R-03 | Load/switch introduz perda de estado parcial. | Média | Crítico | T8-06..08: staging/commit, teste preservação. | Bloqueia aceite. |
| R-04 | glTF malicioso gera overflow/alocação excessiva. | Alta | Crítico | T8-09: checked arithmetic, limites e fixtures. | Parser third-party residual documentado. |
| R-05 | Recuperação DX11 ampla vira redesign DX12. | Média | Alto | T8-11: classificar apenas, cleanup/diagnóstico mínimo. | T9 fica fora. |
| R-06 | Mover callback do Logger quebra lifecycle/ordem. | Média | Alto | T8-13: snapshot/ciclo de vida e testes. | Não usar solução simplista. |
| R-07 | Refatoração visual regressa ED-01. | Média | Alto | T8-14: mudança somente justificada; screenshot Windows. | Gate visual. |
| R-08 | Ferramentas sanitizers indisponíveis no WSL/MSVC. | Alta | Médio | T8-12/15: registrar indisponibilidade, usar alternativas. | **T8-15 CORRIGE PARCIALMENTE (2026-12-19):** ASan (`/fsanitize=address`) está **disponível** no MSVC 19.44 (compila + detecta heap overflow em probe standalone; LIMITATION-T8-15-R1: suíte completa falha com fastfail 0xC0000409 — causa raiz não isolada). PREfast (`/analyze`) engine **ausente** (no-op em probe). D3D11 Debug Layer **indisponível** (DLLs ausentes). LIMITATION-T8-12-R1 parcialmente incorreta (ASan disponível; D3D11 debug realmente indisponível). **G5 T8-12 FECHADO (2026-12-19).** |
| R-09 | Alterações locais preexistentes confundem baseline. | Alta | Alto | T8-01: hashes/diff, não resetar. | Bloqueia alteração sobre arquivo conflituoso sem decisão. |
