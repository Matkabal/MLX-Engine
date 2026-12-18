# Planejamento técnico consolidado — T8

## Diagnóstico atual

A engine contém dois ECS deliberadamente coexistentes: o legado `ecs::Entity`/`EntityManager`/`ComponentSystem`, que dirige `src/scene`, editor e runtime, e `engine::ecs::World`, usado pelos testes atuais. A ED-01 corrigiu persistência de GUID/parent GUID, JSON malformado, gravação contínua por frame, spam de logs, docking e render target off-screen. Essas correções são baseline, não escopo para reimplementar.

A inspeção desta documentação confirmou: operações de consulta/remoção do `ComponentSystem` legado não validam `EntityManager::IsAlive`; `TransformSystem` aceita parent inválido e resolve ciclos por fallback local silencioso; `SceneRepository::SaveScene` escreve diretamente no destino e não valida `create_directories`, escrita, flush ou close; `LoadScene` limpa a saída antes de confirmar êxito e aceita estrutura/versionamento incompletos; `EditorApplication` usa o retorno de `SaveSceneIfChanged()` como `sceneDirty` e ignora falha antes de trocar/limpar projeto; `GltfLoader` valida apenas o primeiro byte do accessor; `AssetManager` usa a string recebida como chave; `Dx11Context` ignora HRESULT de `Present` e vários caminhos usam `ExitProcess`; `Logger` chama observador sob mutex.

## Estratégia

1. **Evidência antes de mudança.** T8-01 congela commit, worktree, comandos, testes e reproduções. Cada correção começa por teste de regressão quando tecnicamente viável.
2. **Invariantes antes de fluxos.** Entidade, geração e parentesco vêm antes de serialização e UI, impedindo que correções posteriores consolidem estados inválidos.
3. **Persistência em camadas.** Salvar transacionalmente (T8-05), carregar em estado temporário (T8-06), separar dirty/resultado de save (T8-07) e só então trocar projeto (T8-08).
4. **Fronteiras externas e recursos.** Validar glTF antes de alterar política de cache; classificar falhas DX11 antes de auditar recursos CPU/GPU.
5. **Correção mínima, teste local.** T8-14 não é refatoração cosmética. T8-15 consolida, não substitui os testes das tarefas anteriores. T8-16 integra e não mascara gates Windows.

## Responsabilidades

O Agente Livre recebe um único contrato, consulta este arquivo, `orchestration.md`, dependências e handoffs concluídos, implementa apenas seu escopo e produz evidência factual. Reviewer valida diffs e evidências. Nenhuma subtarefa muda Harness, requisitos da T9/ED-02 ou arquitetura gráfica futura.

## Integração e preservação

Preservar APIs válidas quando possível; documentar incompatibilidades explícitas; nunca aceitar dados inválidos silenciosamente; preservar cena/projeto anterior em falhas; manter runtime sem dependência do editor. Para C++/DX11, builds MSVC Release e validação Windows são a prova visual; WSL e Wine apenas fornecem evidência limitada. Todas as mudanças deverão manter a fundação visual ED-01.

## Encerramento

T8 encerra somente pelos critérios de [aceite global](acceptance-criteria.md), após [validação](validation-strategy.md), revisão dos handoffs e aprovação do proprietário. Achados sem solução devem constar em `risk-register.md` e `traceability.md`; não se declara aprovação por compilação isolada.
