# Dependências e pontos de integração

```mermaid
graph TD
  A[T8-01 Baseline] --> B[T8-02 ECS legado]
  B --> C[T8-03 Coexistência ECS]
  C --> D[T8-04 Transformações]
  A --> E[T8-05 Save transacional]
  E --> F[T8-06 Load seguro]
  F --> G[T8-07 Dirty/autosave]
  G --> H[T8-08 Troca de projeto]
  A --> I[T8-09 glTF]
  I --> J[T8-10 Asset lifecycle]
  A --> K[T8-11 DX11 erros]
  J --> L[T8-12 Recursos CPU/GPU]
  K --> L
  A --> M[T8-13 Logger]
  G --> N[T8-14 Manutenibilidade]
  H --> N
  K --> N
  M --> N
  B --> O[T8-15 Consolidação]
  D --> O
  H --> O
  L --> O
  N --> O
  O --> P[T8-16 Validação integrada]
```

## Regras

- **Obrigatórias:** setas contínuas: a tarefa posterior não inicia sem handoff aceito e critérios das predecessoras.
- **Recomendadas:** T8-13 pode ser executada depois de T8-01 em paralelo lógico, mas o projeto executa uma tarefa por vez; T8-11 deve anteceder T8-12 para classificar falhas DX antes da auditoria de ownership.
- **Contratos compartilhados:** identidade/geração (T8-02–04); cena persistente (T8-05–08); bounds e ownership de asset (T8-09–12); política de erros/diagnóstico (T8-11–13); matriz de testes (todas → T8-15).
- **Conflitos prováveis:** `SceneRepository.cpp` é compartilhado por T8-05/06; `EditorApplication.cpp` por T8-07/08/14; renderer por T8-11/12/14. Handoff e revisão de diff são gates entre essas alterações.
- **T9:** registrar acoplamentos, sem alterar `IRenderContext`, `IRenderer`, `EngineContext`, `SceneRenderer`, `Dx11Context`, `Dx11Renderer`, Mesh, ShaderLibrary, ImGui/HWND/immediate context ou CMake para antecipar DX12.
