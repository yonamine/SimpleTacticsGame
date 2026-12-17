# SimpleTacticsGame

Demo interativa em **C++23** e **SDL3** com um cavaleiro pixel art animado em uma arena **isométrica 2:1**, com colisões nas bordas e com o cursor do mouse, efeitos sonoros em áudio WAV, controles de câmera via teclado e gamepad, e suporte tanto para **Windows (nativo)** quanto para **WebAssembly (Emscripten)**.

> **Demo online (GitHub Pages):** https://yonamine.github.io/SimpleTacticsGame/

## Recursos

- **Visão isométrica 2:1** com tabuleiro `8×8` em losango, laterais 3D dinâmicas, destaque do ladrilho sob o mouse e sombra elíptica.
- **Cavaleiro animado** (`assets/knight_sprites.bmp`) com 4 direções de caminhada (cima, baixo, esquerda e direita) sincronizadas com a rotação da câmera.
- **Colisões com bordas e mouse:** rebate, varia a direção, troca para uma cor aleatória e dispara efeitos sonoros (`assets/wall_hit.wav` e `assets/mouse_hit.wav`).
- **Controles de câmera** por teclado e gamepad.
- **Multiplataforma:** build nativo Windows (MSVC + vcpkg) e WebAssembly (Emscripten).

## Controles

| Ação | Teclado | Gamepad |
| --- | --- | --- |
| Rotacionar câmera **-90°** (eixo Y) | `Seta Esquerda` | `D-Pad Esquerda`, `L1/LB` ou Analógico Esq. |
| Rotacionar câmera **+90°** (eixo Y) | `Seta Direita` | `D-Pad Direita`, `R1/RB` ou Analógico Esq. |
| Subir elevação da câmera (`+45°`, 1 nível) | `Seta Cima` | `D-Pad Cima` ou Analógico Esq. |
| Descer elevação da câmera (1 nível) | `Seta Baixo` | `D-Pad Baixo` ou Analógico Esq. |
| Colidir com o cavaleiro | Mover o **Mouse** sobre a arena | — |
| Sair (versão nativa) | `ESC` | — |

## Como compilar

### 1. Windows (Nativo — MSVC + CMake + vcpkg)

**Pré-requisitos:**
- Visual Studio (MSVC com suporte a C++23)
- CMake 3.20+
- `vcpkg` configurado na variável de ambiente `VCPKG_ROOT` com os pacotes `fmt` e `sdl3` instalados:
  ```powershell
  vcpkg install fmt:x64-windows sdl3:x64-windows
  ```

**Compilação:**
```powershell
cmake -S . -B build
cmake --build build --config Release
```

### 2. WebAssembly (Emscripten)

**Pré-requisitos:**
- [Emscripten SDK (emsdk)](https://emscripten.org/docs/getting_started/downloads.html) ativado no terminal.

**Compilação:**
```powershell
New-Item -ItemType Directory -Force -Path build-web | Out-Null
em++ src/main.cpp -std=c++23 -O2 -sUSE_SDL=3 -sALLOW_MEMORY_GROWTH=1 --preload-file assets@/assets -o build-web/index.html
```

## Como executar

- **Windows (nativo):**
  ```powershell
  .\build\Release\Project_00.exe
  ```
- **Navegador (local):**
  ```powershell
  python -m http.server 8080 --directory build-web
  ```
  Depois acesse `http://localhost:8080` (clique na tela ou pressione uma tecla para liberar o áudio do navegador).
- **GitHub Pages (online):**
  O workflow [pages.yml](.github/workflows/pages.yml) compila automaticamente a versão Emscripten e publica em `https://yonamine.github.io/SimpleTacticsGame/` a cada push na branch `main`.

## Licença

Este projeto está licenciado sob a **MIT License** — consulte o arquivo [LICENSE](LICENSE) para mais detalhes.
