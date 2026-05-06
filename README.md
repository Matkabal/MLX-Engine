# MLX-Engine

MLX-Engine e um projeto pessoal de estudo sobre programacao de engines 3D, arquitetura de runtime/editor, ECS, renderizacao e tooling em C++ com DirectX 11.

O objetivo deste repositorio nao e competir com engines maduras nem virar uma base de producao imediata. Ele existe como laboratorio tecnico para estudar fundamentos reais de engine programming, testar arquiteturas e consolidar aprendizado.

## Situacao do Projeto

O projeto esta **pausado como roadmap principal**.

Isso significa:
- o MLX-Engine continua sendo um projeto de estudo proprio
- a base atual permanece util como referencia de aprendizado e experimentacao
- o roadmap de crescimento desta engine foi interrompido temporariamente
- o foco de estudo sera deslocado para analisar uma engine real de mercado

## Status Atual da Engine

A base atual ja possui uma estrutura inicial relevante:
- janela Win32
- renderer DirectX 11
- ECS inicial
- scene system com hierarchy e transforms
- editor inicial com ImGui/ImGuizmo
- hierarchy e inspector
- gizmos de edicao
- glTF loading
- serializacao basica
- browser/catalogo de assets inicial

Tambem ja existe uma reestruturacao arquitetural em andamento para:
- separar editor e runtime
- tirar responsabilidades do `main.cpp`
- introduzir `Application`, `EngineContext`, `ProjectManager` e `SceneManager`
- mover a base para targets modulares `mlx_*`

Mesmo assim, a engine ainda deve ser entendida como:
- projeto de estudo
- arquitetura em transicao
- renderer ainda em fase de fundacao
- asset pipeline ainda imaturo
- sem readiness para producao real

## Roadmap Pausado

O roadmap do MLX-Engine esta pausado por decisao tecnica.

Motivo:
- antes de continuar expandindo uma engine propria, faz mais sentido estudar com profundidade a arquitetura de uma engine madura
- isso reduz risco de reforcar decisoes arquiteturais fracas por tempo demais
- a comparacao com uma codebase real ajuda a elevar o criterio de design, ownership, modularizacao e tooling

## Proximo Projeto: Estudo/Fork da Godot

O proximo foco sera um projeto de estudo baseado em **fork/analise da Godot**.

Objetivos desse proximo ciclo:
- estudar uma arquitetura de engine/editor consolidada
- entender como uma engine real separa runtime, editor, scene, renderer e assets
- observar padroes de tooling e pipeline em uma codebase maior
- usar esse estudo como referencia para futuras decisoes no MLX-Engine

O MLX-Engine nao esta descartado. Ele fica como:
- base de estudo propria
- historico de aprendizado
- sandbox para experimentar ideias menores
- referencia comparativa durante o estudo da Godot

## Build

### Configurar

```powershell
cmake -S . -B build_modular
```

### Compilar

```powershell
cmake --build build_modular --config Debug
```

## Executaveis

### Editor

```powershell
.\build_modular\Debug\mlx_launcher.exe
```

### Runtime

```powershell
.\build_modular\Debug\mlx_runtime.exe
```

## Testes

### Rodar binario de testes

```powershell
.\build_modular\Debug\engine_tests.exe
```

### Rodar via CTest

```powershell
ctest --test-dir build_modular -C Debug --output-on-failure
```

## Observacoes

- O repositorio pode conter artefatos e partes legadas enquanto a reestruturacao arquitetural estiver em progresso.
- A prioridade atual nao e feature grafica nova; e organizacao, desacoplamento e qualidade de fundacao.
- O estudo da Godot sera usado como referencia arquitetural, nao como substituicao automatica do que ja foi construido aqui.
