# rGBA

Frontend desktop em **C++20 + Qt 6 Widgets** inspirado no mGBA para jogar Game Boy Advance com **RetroAchievements Hardcore** usando o RetroArch oficial + núcleo `mgba_libretro` incorporados em uma janela única.

## Principais recursos

* **Janela única (X11/XWayland no Linux):** incorpora o vídeo do RetroArch em proporção exata 3:2 com escalas de 1× a 5× e tela cheia (`F11` / `Alt+Enter`).
* **RetroAchievements Hardcore:** login nativo via token (sem salvar senha em disco) + painel nativo de conquistas (`F2`) com suporte a **Multiset/Subsets oficiais**, ordenação, busca e filtros combináveis (`Somente perdíveis`, `Somente bloqueadas`).
* **Controles e velocidade:** remapeamento completo de teclado (com detecção de conflitos), suporte a controle físico via autoconfig, **FPS alvo personalizado** ao vivo separado do **avanço rápido ilimitado** (`Espaço` / `Tab`).
* **Usabilidade e segurança de saves:** ROMs recentes, arrastar e soltar `.gba`/`.zip`/`.7z`, abertura via CLI, exceções automáticas de BIOS por jogo (ex.: *Professor Oak Challenge*), backup rotativo automático dos `.srm` e trava contra sessões duplicadas.

## Compilação no Fedora (Linux)

```bash
sudo dnf install cmake ninja-build qt6-qtbase-devel libX11-devel libxcb-devel
cmake --preset linux-release
cmake --build --preset linux-release
ctest --preset linux-release
```

## Instalação local no menu Jogos (KDE / Linux)

Instala em `~/.local/opt/rgba/` com ícone próprio e atalho em **Jogos → rGBA**:

```bash
./packaging/linux/install.sh
```

Para remover apenas o `rGBA` (preservando `~/Jogos/`, `~/.config/rGBA/` e o RetroArch):

```bash
~/.local/opt/rgba/uninstall.sh
```
