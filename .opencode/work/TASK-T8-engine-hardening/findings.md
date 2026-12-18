# Achados da auditoria T8

| ID | Classe | Sev. | Evidência atual | Destino |
|---|---|---|---|---|
| F-01 | Defeito confirmado por inspeção | Crítica | `ComponentSystem::{Has,Get,Remove}` consulta `sparse_` por índice sem `IsAlive`; slot reutilizado pode expor componente de geração anterior. | T8-02 |
| F-02 | Risco técnico fundamentado | Alta | `engine::ecs::World::{RemoveComponent,GetComponent,HasComponent}` não valida `IsAlive`; World é usado por testes, coexistência precisa de contrato explícito. | T8-03 |
| F-03 | Defeito confirmado por inspeção | Alta | `TransformSystem::Update` trata ciclo retornando matriz local no nó detectado; parent inexistente/obsoleto é silenciosamente local; recursão não tem limite. | T8-04 |
| F-04 | Defeito confirmado por inspeção | Crítica | `SceneRepository::SaveScene` abre destino diretamente, ignora erro de `create_directories`, `out`/flush/close; retorno pode ser verdadeiro após I/O falhar. | T8-05 |
| F-05 | Defeito confirmado por inspeção | Alta | `LoadScene` limpa `outObjects` antes do parse, aceita ausência de `objects`/versão e ignora mesh inválida; não há commit transacional. | T8-06 |
| F-06 | Defeito confirmado por inspeção | Crítica | `EditorApplication.cpp` atribui `ctx.sceneDirty = SaveSceneIfChanged()` durante atualização de UI; retorno significa gravação, não alteração pendente. Switch/return chama save e pode limpar/abrir sem confirmar sucesso. | T8-07, T8-08 |
| F-07 | Defeito confirmado por inspeção | Crítica | `GltfLoader::GetAccessorView` valida offset inicial mas não extensão `count/stride/element`; leituras posteriores usam `reinterpret_cast` e aritmética sem limite total. | T8-09 |
| F-08 | Risco técnico fundamentado | Média | `AssetManager::LoadGltf` usa `assetPath` textual como cache key; equivalentes podem duplicar e não há política documentada de invalidação na troca de projeto. | T8-10 |
| F-09 | Defeito confirmado por inspeção | Alta | `Dx11Context::EndFrame` ignora HRESULT de `Present`; `ThrowIfFailed` em Context/Renderer/Shader usa `ExitProcess`, impedindo cleanup/controlado. | T8-11 |
| F-10 | Hipótese que exige investigação | Alta | ownership CPU/GPU é majoritariamente `ComPtr`/smart pointer, mas criação parcial, resize, cache de renderer e shutdown requerem matriz de ownership e ferramentas reais. | T8-12 |
| F-11 | Defeito confirmado por inspeção | Alta | `Logger::Log` chama `observer_` enquanto `mutex_` está bloqueado; callback reentrante chama Logger e pode deadlock. Flush por entrada é custo potencial, não defeito isolado. | T8-13 |
| F-12 | Débito técnico | Média | `EditorApplication` concentra frame/UI/estado/salvamento/switch; extração só é justificável após correções funcionais. | T8-14 |
| F-13 | Problema já corrigido | — | `UpdateViewport` atualiza struct antes do throttle; target off-screen está presente. Não reabrir sem regressão. | T8-16 validação |
| F-14 | Problema já corrigido | — | Persistência GUID/hierarquia SceneAsset e robustez JSON foram validadas pela ED-01. | T8-15 regressão |
| F-15 | Limitação de validação | Média | testes versionados cobrem principalmente `engine::ecs::World` e `SceneAsset`; pipeline legado, DX11 e UI dependem de novos testes/gates Windows. | T8-15 |
| F-16 | Marco futuro | — | Acoplamentos DX11 (`Dx11Context`, `Dx11Renderer`, `IRenderContext`, ImGui HWND/immediate context) devem ser inventariados para T9, sem criar RHI agora. | T8-11/12/14 |

Nenhuma hipótese é apresentada como defeito confirmado. F-01, F-04, F-06, F-07, F-09 e F-11 exigem prioridade alta/crítica por poderem causar estado incorreto, perda de dados, leitura fora de limites, encerramento abrupto ou deadlock.
