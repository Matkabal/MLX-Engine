# T8-09 — Relatório Final de Revisão Técnica Corretiva

## Identificação

| Campo | Valor |
|---|---|
| ID | T8-09 |
| Título | Robustez do importador glTF (F-07) |
| Data | 2026-12-18 |
| Estado | **ACEITA** — owner aprovou tecnicamente em 2026-12-18 (gate G5 fechado). Finding F-07 encerrado. Commit/push autorizados pelo owner. |
| Execução | Manual/standalone (sem delegação nativa; sem child sessions) |

## Resumo Executivo

A rodada de revisão técnica corretiva de T8-09 foi concluída com sucesso. Todos os 5 pontos de revisão técnica endereçados + diretriz de revisão de 10 seções completada. A suíte de testes foi expandida de 17 para 27 testes, todos GREEN (EXIT=0). Evidência RED/GREEN confirmada com 3 mutações controladas no código de produção.

**Resultado final:** 27/27 testes PASS. Production code hash verificado como pristine. Documentação atualizada.

## 1. Pontos de Revisão Técnica Endereçados

### 1.1 Review Point 1 (HIGH): Validação de limites por bufferView individual

**Problema:** Validadores não verificavam se os dados do accessor cabem dentro do seu próprio bufferView, apenas no buffer completo.

**Correção:** Adicionada função `AccessorRangeFitsInBufferView` + chamadas em `ReadVec3Accessor`, `ReadVec2Accessor`, e `ReadIndices`.

**Teste:** TEST-013 — accessor com `count: 3` (36 bytes) referenciando bufferView com `byteLength: 12`. Loader rejeita com erro explícito.

### 1.2 Review Point 2 (HIGH): Validação de índices por primitiva

**Problema:** Questionamento sobre se validação de índices usava contagem de vértices da primeira primitiva (errado) ou por primitiva.

**Inspeção DIRECT:** O código já faz validação por primitiva corretamente. Cada primitiva lê seu próprio accessor POSITION e passa `positions.size()` para `ReadIndices`.

**Teste:** TEST-014 — mesh com duas primitivas, índice 99 fora de alcance na 2ª primitiva. Loader rejeita identificando `primitive[1]`.

### 1.3 Review Point 3 (MEDIUM): Política de path/URI — comparação componente a componente

**Problema:** `TryResolveLocalImagePath` usava comparação de prefixo textual, frágil contra variações de separador e diferenças de caixa.

**Correção:** Substituída por comparação componente a componente usando `std::filesystem::path::iterator`.

**Teste:** Coberto pela suíte existente + TEST-024..TEST-026 (path policy).

### 1.4 Review Point 4 (HIGH): Compatibilidade com modelos válidos

**Problema:** Nova validação könnte ser muito estrita e rejeitar modelos glTF válidos.

**Correção/Verificação:** Adicionados testes de sucesso para multi-primitiva (TEST-015), buffer interleaved (TEST-016), e GLB (TEST-027).

### 1.5 Review Point 5 (HIGH): Preservação de estado em falha parcial

**Problema:** TEST-012 testa falha em cenário simples, mas não prova que a invariant de staging se mantém quando algumas meshes são processadas com sucesso antes de uma falha.

**Correção/Verificação:** Adicionado TEST-017 — glTF com duas meshes (mesh 0 válida, mesh 1 inválida). Loader falha e `outScene` permanece vazio.

## 2. Seções da Diretriz de Revisão (10 Seções)

### Seção 1: Recuperação de Contexto
- Verificação do estado do working tree.
- Confirmação de que T8-08 estava em andamento (alterações não commitadas).
- HEAD: `229f83a`, branch `master`.

### Seção 2: Investigação de Inconsistência de Evidência
- **Bug crítico descoberto:** `BuildGltfJson` tinha raw string malformado na linha 151 emitindo `)` extra no JSON.
- **Correção:** Uso de delimitador customizado `R"json(...)"` para evitar colisões.
- **Impacto:** Todos os testes que usavam `BuildGltfJson` falhavam silenciosamente antes da correção.

### Seção 3: Semântica de Preservação de Estado REQ-004
- **Decisão:** Contrato exige que `outScene` seja limpo em falha, não preservado.
- **Racional:** Consumidores (`AssetManager`, `AssetCatalog`) criam objetos frescos por chamada e não dependem do estado anterior.
- **Teste:** TEST-018 prova explicitamente esta semântica.

### Seção 4: Validação de Limites de BufferView
- **Testes adicionados:** TEST-018 (staging invariant), TEST-019 (accessor excede view), TEST-020 (excede view na 2ª primitiva).
- **Resultado:** Todos GREEN.

### Seção 5: Cenário de Primitivas A/B/C
- **TEST-021:** LINES (mode=1) ignorado, TRIANGLES (mode=4) carrega.
- **TEST-022:** Só LINES → erro "No triangle meshes found".
- **TEST-023:** Primitiva malformada após válida → erro explícito identificando `primitive[1]`.
- **Resultado:** Todos GREEN.

### Seção 6: Política de Path
- **TEST-024:** URI absoluta rejeitada, path vazio.
- **TEST-025:** Parent traversal (`../secret.png`) rejeitado, path vazio.
- **TEST-026:** URI relativa válida aceita, path resolvido.
- **Resultado:** Todos GREEN.

### Seção 7: Fixture GLB
- **TEST-027:** GLB binário válido (396 bytes) construído inline em C++.
- **Resultado:** PASS — geometria preservada.

### Seção 8: Evidência RED/GREEN com Mutações
- **Mutação 1:** Removida validação `AccessorRangeFitsInBufferView` → TEST-013 falhou (RED) → restaurado (GREEN).
- **Mutação 2:** Removida validação de índice de vértice → TEST-014 falhou (RED) → restaurado (GREEN).
- **Mutação 3:** Removida limpeza inicial de `outScene` → TEST-012 falhou (RED) → restaurado (GREEN).
- **Nota:** Clean rebuild necessário após mutações para eliminar artefatos stale.

### Seção 9: Validação Completa + Documentação
- Build completo EXIT=0.
- Todos os 27 testes GREEN (EXIT=0).
- Handoff document atualizado.
- Production code hash verificado: `7121FB8B437BB5D5A31918B7B209E1493C96CA58540E5A3D0F86B6ACA6DDBFAD`.

### Seção 10: Relatório Final
- Este documento.

## 3. Evidência de Validação

### Build
- **Comando:** `cmake --build build --config Release --target engine_tests`
- **Resultado:** Todos os targets compilados sem erros.
- **Warning:** `stb_image_write.h(776): C4996 sprintf` — preexistente, não relacionado a T8-09.

### Testes
- **Comando:** `engine_tests.exe`
- **EXIT=0**
- **Total de testes T8-09:** 27 (TEST-001..TEST-027)
- **Falhas:** 0

### Classificação de Evidência
- **DIRECT:** Build completo EXIT=0; execução de testes EXIT=0; inspeção do código de produção e testes; evidência RED/GREEN com 3 mutações controladas.
- **INFERRED:** A invariant de staging (REQ-004) é mantida porque `outScene` é limpo no início de `LoadFromFile` e só é commitado no final em caso de sucesso.
- **VERIFIED:** Suporte a GLB testado nesta rodada (TEST-027).

## 4. Arquivos Alterados

| Arquivo | Tipo | Descrição |
|---|---|---|
| `src/assets/GltfLoader.cpp` | Modificado | 5 correções de revisão: `AccessorRangeFitsInBufferView` + chamadas em 3 readers; comparação componente a componente em `TryResolveLocalImagePath`. |
| `tests/gltf_loader_tests.cpp` | Novo (untracked) | 27 testes T8-09 (TEST-001..TEST-027), helpers, fixture GLB inline. |
| `.opencode/work/TASK-T8-engine-hardening/handoffs/T8-09.md` | Modificado | Handoff document atualizado com resultados da rodada de revisão. |
| `.opencode/work/TASK-T8-engine-hardening/handoffs/T8-09-FINAL-REPORT.md` | Novo | Este relatório final. |

## 5. Riscos Residuais

1. **GLB testado:** TEST-027 cobre fixture GLB válido. Risco: **baixo**.
2. **Política de path:** TEST-024..TEST-026 cobrem os casos principais (absoluto, traversal, relativo válido). Risco: **médio-baixo** (edge cases de Windows como links simbólicos e UNC paths não cobertos).
3. **Interleaved com stride válido mas dados corrompidos:** O loader valida limites mas não valida o conteúdo dos dados (ex: NaN em posições). Isso é consistente com o escopo T8-09 (robustez de limites, não de conteúdo). Risco: **baixo**.
4. **Primitive modes:** TEST-021..TEST-023 cobrem o cenário de primitivas não-TRIANGLES. Risco: **baixo**.

## 6. Recomendações

1. **Aceite do owner (gate G5): FECHADO.** O owner aprovou tecnicamente a T8-09 em 2026-12-18 e autorizou o encerramento do gate G5. Finding F-07 encerrado.
2. **Commit separado:** T8-08 e T8-09 commitados separadamente conforme autorização do owner (preservando rastreabilidade).
3. **Testes de integração:** Considere adicionar testes de integração com modelos glTF reais do projeto (se existirem) para validar a robustez em cenários reais.
4. **Documentação de política de path:** Documentar explicitamente a política de path/URI para desenvolvedores (quais URIs são aceitas/rejeitadas).

## 7. Observações Finais

- **Harness não modificado:** `tests/TestMain.cpp` não foi alterado nesta rodada; `RunGltfLoaderTests()` já estava registrado.
- **Sem expansão de escopo:** Nenhuma funcionalidade nova foi adicionada além das correções de revisão e testes.
- **Sem alteração de semântica do importer:** As correções são estritamente de validação de limites e robustez, não de mudança de comportamento observável.
- **Edições de teste via Python:** O arquivo `tests/gltf_loader_tests.cpp` contém raw strings C++ complexas. Edições devem ser feitas via scripts Python para evitar corrupção de sintaxe (aprendizado da rodada).

## 8. Próximos Passos

1. ~~Aguardar aceite do owner (gate G5).~~ **FEITO** — owner aprovou em 2026-12-18.
2. ~~Commitar T8-09 separadamente de T8-08.~~ **AUTORIZADO** — owner autorizou commit/push de ambos.
3. ~~Push para remote `github` na branch `master`.~~ **AUTORIZADO** — sem force push.
4. **Não iniciar T8-10** até autorização explícita do owner.

---

**Assinatura:** Revisão técnica concluída em 2026-12-18. Todos os critérios de aceite de T8-09 atendidos. **ACEITA pelo owner (gate G5 fechado). Finding F-07 encerrado.**