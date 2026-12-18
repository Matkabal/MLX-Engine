# Estratégia de validação

## Pirâmide de evidência

1. **Unitários determinísticos:** ECS, serialization, loader, Logger, AssetManager; fixtures pequenas e falhas injetadas.
2. **Integração:** SceneManager/Repository, switch de projeto, editor/runtime quando o ambiente permitir.
3. **Falhas controladas:** diretório sem permissão, stream que falha, JSON/glTF truncado, HRESULT simulado/adaptado, parent inválido, callback reentrante.
4. **Análise:** `/W4 /permissive-` MSVC, warnings relevantes, análise estática suportada; ASan/UBSan só onde compilador/ambiente permitirem e com limitações registradas.
5. **DX11/Windows:** Debug Layer, live-object report, device removed/reset, resize e UI nativa. WSL/Wine não provam gráfico nativo.

## Regras

- Teste primeiro quando reproduzir for viável; registrar falha antes e sucesso depois. Se impossível, registrar causa, evidência alternativa e risco residual.
- Rodar testes de `engine_tests` em diretório temporário devido ao caminho relativo conhecido de `scene_asset_roundtrip.json`.
- Builds de editor/runtime em Release; não desabilitar assertions, ignorar exceções ou remover teste para obter verde.
- Toda validação informa comando, CWD, versão/commit, saída, exit code, DIRECT/INFERRED/BLOCKED.
- Persistência valida conteúdo anterior e posterior; concorrência usa timeout para que deadlock seja evidência, não travamento infinito.
