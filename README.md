# rGBA

Frontend desktop em **C++20 + Qt 6 Widgets** inspirado no mGBA para jogar Game Boy Advance com **RetroAchievements Hardcore** usando o RetroArch oficial + núcleo `mgba_libretro` incorporados em uma janela única.

## Compilação rápida no Fedora (Linux)

```bash
sudo dnf install cmake ninja-build qt6-qtbase-devel libX11-devel libxcb-devel
cmake --preset linux-debug
cmake --build --preset linux-debug
ctest --preset linux-debug
```

Para executar a prova de conceito:

```bash
./build/linux-debug/rGBA
```
