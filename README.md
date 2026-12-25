<div align="center">

<img src="resources/icons/rgba.svg" width="128" height="128" alt="rGBA logo" />

<h1>rGBA</h1>

<hr />

<p><strong>A native, lightweight mGBA-inspired desktop frontend for Game Boy Advance in C++20 and Qt 6.</strong></p>

<p>
Single-window GBA gameplay with official <strong>RetroAchievements Hardcore</strong> &amp; <strong>Multiset/Subset</strong> support — powered by <code>Qt 6 Widgets</code>, <code>RetroArch</code>, and the official <code>mGBA</code> Libretro core, with isolated per-session configs, custom target FPS separate from unlimited fast-forward, and clean <strong>English / Português (Brasil)</strong> localization.
</p>

<p>
  <img src="https://img.shields.io/badge/platforms-Linux%20%7C%20Windows-2b7de9" alt="Platforms" />
  <img src="https://img.shields.io/badge/C%2B%2B-20-00599C" alt="C++20" />
  <img src="https://img.shields.io/badge/Qt-6%20Widgets-41CD52" alt="Qt 6 Widgets" />
  <img src="https://img.shields.io/badge/RetroAchievements-Hardcore%20%2B%20Subsets-f4a226" alt="RetroAchievements Hardcore" />
</p>

</div>

---

## Highlights

- **Single-Window Desktop Ergonomics (Linux X11/XWayland & Windows x64):** Embeds the official RetroArch viewport directly inside a clean `3:2` Qt window with integer window scales (`1×`–`8×`), fullscreen (`F11` / `Alt+Enter`), drag-and-drop (`.gba`, `.zip`, `.7z`), recent ROMs, and CLI launch.
- **Official RetroAchievements Hardcore without RetroArch's UI:** Native token-based login in **Tools → Settings** (your password is never written to disk; tokens are stored with `0600` permissions) and live Hardcore confirmation in the status bar.
- **Native Achievements & Subsets Panel (`F2`):** Non-modal viewer powered by `r=achievementsets` and read-only `r=unlocks` with Base Set / Subset switching, cached badges, live unlock updates, sorting, search, and combinable **Missable Only** + **Locked Only** toggles.
- **Controls & Live Custom Target FPS:** Full keyboard remapping (including `Tab` and `Space`) with conflict detection, automatic physical gamepad autoconfig, and optional built-in frame limiters (GLX/EGL `librgba_fps_limiter.so` on Linux; official Vulkan layer `VK_LAYER_RGBA_fps_limiter` on Windows) that let you set any custom base target FPS (updatable live!) while keeping `Space` / `Tab` free for unlimited fast-forward.
- **BIOS & Save Safety:** Completely isolated RetroArch config & mGBA core options (never modifies your personal `retroarch.cfg`), specific GBA BIOS `.bin` file selection with automatic session staging and official MD5 verification (supporting official or alternative BIOS files like `open_gba_bios.bin`), per-game BIOS intro skip patterns (e.g., *Professor Oak Challenge*), automatic rolling `.srm` backups (last 3 per game), and concurrent save lock protection (`QLockFile`).
- **Automatic Localization:** Detects your OS language (`English` / `Português (Brasil)`) automatically via `QLocale::system()`, allows manual override in Settings, and syncs RetroArch's in-game notification language (`user_language`).

---

## Audio

Adjust **Game volume** from 0% to 100% in **Audio/Video** or **Tools → Settings → Audio & Video**. The same settings page controls the FPS counter and whether new games start muted. Mute keeps your selected level. During play, the slider sends gradual 0.5 dB adjustments to RetroArch.

Enable **Achievements → Play sound when an achievement is unlocked** to hear notifications even with game audio muted. Use **Tools → Settings → RetroAchievements → Test unlock sound** to preview the effect. rGBA checks its configuration folder, the folder beside its executable, then RetroArch’s `assets/sounds` for `unlock.wav` or `unlock.ogg`. If no custom or RetroArch sound is found, rGBA plays its built-in chime on Windows and Linux. A system alert is used only if playback fails.

Linux playback uses `pw-play` or `paplay`. Windows source builds require Qt Multimedia, included by the Windows CI workflow.

## Video drivers

**Tools → Settings → Audio & Video** defaults to **Automatic (recommended)** on new installations. Existing driver preferences are kept. A manual choice gets priority among compatible drivers.

| Platform | Automatic at native speed | Automatic with custom FPS |
|---|---|---|
| Windows | Direct3D 11 → OpenGL Core → Vulkan | Vulkan → Direct3D 11¹ → OpenGL Core¹ |
| Linux | OpenGL Core → OpenGL → Vulkan | OpenGL Core → OpenGL → Vulkan¹ |

¹ These drivers run at native speed if all drivers compatible with the limiter fail. The status bar shows the session driver and any custom FPS target. Settings shows the current session and the planned driver for the next launch.

If RetroArch reports a video initialization failure before the game window is embedded, rGBA waits for the process to exit and tries each remaining driver once. Retries keep the save lock and the original backup. They do not change your saved preference.

## Save files

In **Tools → Settings → Paths & BIOS**, choose the internal rGBA folder or a custom directory under **Save files**. **Open folder** shows the selected location. New installations use the internal folder. Upgrades keep the existing save location, including the old isolated folder if it was enabled. Changing folders does not move saves or backups.

## Shortcuts

| Shortcut | Action |
|---|---|
| `Ctrl+O` | Open ROM |
| `Ctrl+P` | Pause / Resume |
| `Ctrl+R` | Reset game (with confirmation) |
| `Ctrl+W` | Close current game (with confirmation) |
| `Ctrl+Q` | Quit rGBA |
| `F11` / `Alt+Enter` | Toggle fullscreen |
| `F2` | Open native Achievements & Subsets panel |
| `F1` | Open internal RetroArch menu (fallback) |
| `Space` / `Tab` | Fast-forward (hold / toggle, customizable) |

---

## Requirements (Linux)

- **Runtime:** `retroarch` (`1.22+` recommended for official RetroAchievements Multiset/Subsets) + `mgba_libretro.so`, Qt 6 runtime (`>= 6.8`), X11/XWayland
  - **Fedora:** `sudo dnf install retroarch libretro-mgba qt6-qtbase`
  - **Debian / Ubuntu:** `sudo apt install retroarch libretro-mgba libqt6widgets6 libqt6network6`
  - **Arch Linux:** `sudo pacman -S retroarch libretro-mgba qt6-base`
- **Build (only if compiling from source):** CMake `>= 3.24`, Ninja, GCC/Clang with C++20, `qt6-qtbase-devel`, `libX11-devel`, `libxcb-devel`

---

## Installing from GitHub Releases

### Linux x64

Download `rGBA-linux-x64.tar.gz` from the latest GitHub Release, extract it, and run the installer (no compiler or CMake required):

```bash
tar -xzf rGBA-linux-x64.tar.gz
cd rGBA-linux-x64
./install.sh
```

This installs `rGBA` and `librgba_fps_limiter.so` into `~/.local/opt/rgba/`, installs the vector icon, and adds **Games → rGBA** to your desktop launcher. Running `./install.sh` from a newer release updates `rGBA` in place without touching your settings (`~/.config/rGBA/`) or `.srm` saves.

To remove `rGBA` later (leaving ROMs, saves, `~/.config/rGBA/`, and RetroArch untouched):

```bash
~/.local/opt/rgba/uninstall.sh
```

### Windows x64 (Portable ZIP)

1. Install the official **RetroArch** (`1.22+` recommended for official RetroAchievements Multiset/Subsets) from [retroarch.com](https://www.retroarch.com/?page=platforms), then inside RetroArch go to **Online Updater → Core Downloader** and install **Nintendo - Game Boy Advance (mGBA)**.
2. Download `rGBA-windows-x64.zip` from the latest GitHub Release, extract it anywhere (Qt 6 DLLs and the Vulkan FPS limiter layer are bundled), and run **`rGBA.exe`**.
3. Updating to a newer release is just replacing the extracted folder — your settings (`%APPDATA%/rGBA/` or `%LOCALAPPDATA%/rGBA/`) and `.srm` saves stay untouched.

---

## Building from Source (Linux)

On Fedora:

```bash
sudo dnf install cmake ninja-build qt6-qtbase-devel libX11-devel libxcb-devel
```

Configure, build, and run tests:

```bash
cmake --preset linux-release
cmake --build --preset linux-release
ctest --preset linux-release
```

Run directly from the build directory, or install locally from source via `./packaging/linux/install.sh`:

```bash
./build/linux-release/rGBA
```

---

## Architecture Overview

```text
rGBA
├── src/app/           Startup, XWayland setup, locale initialization
├── src/i18n/          Lightweight QTranslator backed by embedded JSON catalogs
├── src/ui/            MainWindow, mGBA-style SettingsDialog, AchievementsDialog
├── src/session/       Session state machine, QProcess lifecycle, save backups & QLockFile
├── src/retroarch/     Isolated config/core-options builder, UDP 127.0.0.1 client, log parser, RA API
├── src/input/         Keyboard/gamepad bindings and conflict validation
├── src/config/        Platform path discovery and separated settings/credentials persistence
└── src/platform/
    ├── WindowHost.hpp Platform-neutral embedding & host shortcut contract
    ├── linux/         X11WindowHost (X11/XWayland + XGrabKey) & librgba_fps_limiter.so
    └── windows/       Win32WindowHost (native HWND + WH_KEYBOARD_LL) & rgba_fps_limiter.dll (Vulkan layer)
```
