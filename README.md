<div align="center">

<img src="docs/locandina.png" alt="Micropolis 360 Poster" width="340" />

# Micropolis 360

**Educational open-source 3D diorama port of [SimHacker/micropolis](https://github.com/SimHacker/micropolis) for Xbox 360, Windows x64 Portable, Linux x64 Portable, and Sony PSP**

Developed by **[Garage Zero Lab](https://github.com/garagezerolab)** with the assistance of **Gemini AI** · Licensed under **GNU GPLv3**

</div>

---

## About This Project (Educational & AI-Assisted)

**Micropolis 360** is an **educational, experimental project** created to explore cross-platform 3D graphics porting, retro/modern console rendering pipelines, and asset optimization on constrained hardware — built with the help of **Gemini AI** (Google DeepMind) and released openly for learning and community fun.

It brings the original open-source **`MicropolisCore`** city-building simulation (*Will Wright / Don Hopkins / Electronic Arts Inc.*) into a modern **3D diorama** world while preserving 100% of the original mechanics, balance, **24 classic cities**, and **8 classic scenarios**.

### Key Features
- **48 3D models** (glass & art-deco skyscrapers, commercial and residential buildings, factories with chimneys, stations, hospital, stadium, seaport, airport, suspension bridge towers, vehicles, trains, airplanes, helicopters, ships, and sculpted trees).
- **Animated 3D giant monster** (10 keyframes) and **all 6 original disasters** (*Fire, Flood, Tornado, Earthquake, Monster Attack, Nuclear Meltdown*) with automatic unpause and camera focus on the event.
- **Real-time Day / Sunset / Night cycle** with warm illuminated windows, shaped riverbanks, atmospheric haze, and mountain horizon layers.
- **Built-in audio:** 35 original Micropolis sound effects + gentle ambient synth pad.
- **Bilingual UI (English / Italian)** with live interactive minimap, RCI demand bars, news ticker, budget, evaluation, 10/120-year history graphs, tile inspector, and **4 save slots**.
- **Single-file, self-contained builds** with **platform-aware branding** (`MICROPOLIS 360` on Xbox 360, `MICROPOLIS WINDOWS` on Windows x64 Portable, `MICROPOLIS LINUX` on Linux x64 Portable, and `MICROPOLIS PSP` on Sony PSP).
- **Open-source UI font:** [Selawik 1.01](https://github.com/microsoft/Selawik) (*SIL Open Font License 1.1*).

---

## Real Screenshots

### Xbox 360 (`micropolis360.xex`)
| Day | Night |
| :---: | :---: |
| ![Xbox 360 Day](docs/screenshots/xbox360_day.png) | ![Xbox 360 Night](docs/screenshots/xbox360_night.png) |

### Windows x64 Portable (`Micropolis360_Portable.exe`, `1600×900`, DirectX 11, 4× MSAA)
| Title Screen (`MICROPOLIS WINDOWS`) | Gameplay (New City) |
| :---: | :---: |
| ![Windows Title](docs/screenshots/windows_title.png) | ![Windows Gameplay](docs/screenshots/windows_portable.png) |

### Sony PSP (`Micropolis360.iso`, `480×272`, native `sceGu`/`sceGum`)
| Title Screen (`MICROPOLIS PSP`) | Gameplay (`SEL: Cam`) |
| :---: | :---: |
| ![PSP Title](docs/screenshots/psp_title.png) | ![PSP Gameplay](docs/screenshots/psp_gameplay.png) |

### Linux x64 Portable (`MicropolisLinux_x64`, `1280×720`, SDL2 + OpenGL)
| Title Screen (`MICROPOLIS LINUX`) | Gameplay (Kyoto) |
| :---: | :---: |
| ![Linux Title](docs/screenshots/linux_title.png) | ![Linux Gameplay](docs/screenshots/linux_gameplay.png) |

---

## Releases & How Each Platform Works

Each release binary is completely self-contained and embeds all textures, 3D models, cities, scenarios, sound effects, and fonts (no external asset folders required).

| Platform | Release File | Runtime / Tech | Save Location |
| :--- | :--- | :--- | :--- |
| **Xbox 360** *(RGH / JTAG / Xenia)* | `micropolis360.xex` | Native PPC `xsdk` + ATI Xenos GLSL shaders (`1280×720`, direct-to-eDRAM 2-pass) | `game:\saves\` |
| **Windows x64 Portable** | `Micropolis360_Portable.exe` | Native Direct3D 11 (`4× MSAA`), static CRT (`/MT`), WinMM audio, XInput + Mouse/Keyboard | `saves\` next to the `.exe` |
| **Linux x64 Portable** | `MicropolisLinux_x64` | Native SDL2 + OpenGL 2.1 (`1280×720`, resizable, 2048px decoded textures + night atlas), `48 kHz` audio | `saves/` next to the binary |
| **Sony PSP** *(CFW / PPSSPP)* | `Micropolis360.iso` | Native `sceGu`/`sceGum` VFPU (`480×272`, 333 MHz), swizzled mipmaps, `44.1 kHz` float-LUT audio | `ms0:/PSP/SAVEDATA/MICROPOLIS360/` |

---

### 1. Xbox 360 (`micropolis360.xex`)
- **How it works:** A native unsigned Xbox 360 executable compiled with `xsdk` (GCC `powerpc-xsdk-elf` + VMX128 optimizations) targeting real RGH/JTAG consoles and Xenia Canary. All textures, 3D models, cubemaps, shaders, cities, scenarios, and SFX are embedded directly inside the `.xex` (~24 MiB).
- **Installation:** Copy `micropolis360.xex` (you may rename it to `default.xex`) into a folder on HDD/USB (e.g. `Hdd1:\Games\Micropolis360\`) and launch it from Aurora, Freestyle Dash, or XeXMenu.
- **Saves:** Automatically stored in `game:\saves\` (up to 4 slots). *(Note: Xenia may treat `game:\` as read-only depending on configuration.)*
- **Controls (Xbox 360 Controller):**
  - `LS` / `D-Pad`: Move cursor (camera-relative)
  - `RS`: Orbit / tilt 3D camera
  - `LT` / `RT`: Zoom out / in
  - `RS Click`: Cycle camera preset (*Diorama 3D / Isometric / Top-Down / Cinematic*)
  - `LS Click`: Cycle simulation speed (*Pause / 1× / 2× / 3×*)
  - `A`: Build / drag-paint roads, rails, power lines, bulldozer, parks
  - `B`: Quick-switch to Bulldozer (or Back in menus)
  - `X`: Inspect tile (Query)
  - `LB` / `RB`: Previous / next tool
  - `Y`: Toggle quick category drawer
  - `Back`: Cycle data overlay maps (*Power, Population, Land Value, Crime, Pollution, Traffic, Fire/Police, Growth*)
  - `Start`: Pause menu (*Budget, Evaluation, Graphs, Disasters, Save/Load, Options*)

---

### 2. Windows x64 Portable (`Micropolis360_Portable.exe`)
- **How it works:** A single portable 64-bit Windows executable (~24 MiB) with **zero installer** and **no external DLLs** beyond standard Windows components (`d3d11.dll`, `D3DCOMPILER_47.dll`, `XINPUT9_1_0.dll`, `WINMM.dll`). Displays **`MICROPOLIS WINDOWS`** on startup and supports both **Keyboard/Mouse** and **Xbox Controllers (XInput)**.
- **Installation:** Place `Micropolis360_Portable.exe` in any writable folder and double-click to launch.
- **Saves:** Stored in a `saves\` subfolder automatically created next to the `.exe`.
- **Input Improvements:**
  - Smooth **pixel-delta right-click camera orbit** (frame-rate independent, no excessive acceleration).
  - Calibrated **mouse-wheel zoom** (`±2.2` units per notch).
  - Filtered `WM_KEYDOWN` auto-repeat and edge-triggered `Esc` handling so menus, drawers, and overlays never flicker open/closed when holding a key.
- **Controls (Keyboard & Mouse):**
  - `WASD` / `Arrow keys`: Move cursor (camera-relative)
  - `Left-Click` (hold & drag): Build / paint tools
  - `Right-Click` (drag): Smoothly orbit & tilt the 3D camera
  - `Right-Click` (quick tap) / `Backspace`: Bulldozer / Back in menus
  - `Mouse Wheel` / `+` `-`: Zoom in / out
  - `Q` / `E`: Rotate camera left / right
  - `[` / `]`: Previous / next tool
  - `Tab` / `Y`: Toggle quick category drawer
  - `I` / `X`: Inspect tile (Query)
  - `O` / `M`: Cycle data overlay maps
  - `C`: Cycle camera preset
  - `P` / `F`: Cycle simulation speed
  - `Esc`: Pause menu / Back
  - `F11` / `Alt + Enter`: Toggle borderless fullscreen

---

### 3. Linux x64 Portable (`MicropolisLinux_x64`)
- **How it works:** A self-contained native 64-bit Linux executable (~19 MiB) using **SDL2 + OpenGL 2.1**. Embeds all full-resolution **2048×2048** textures (decoded at startup with mipmaps + generated night-window atlas), all 48 3D models, the animated 3D giant monster, Selawik OFL font, 24 cities, 8 scenarios, and 35 SFX (`48 kHz` SDL2 audio). Displays **`MICROPOLIS LINUX`** on startup.
- **Installation:** Make executable (`chmod +x MicropolisLinux_x64`) and run `./MicropolisLinux_x64`. Requires standard system `libSDL2-2.0` and `libGL` runtime libraries.
- **Saves:** Automatically stored in a `saves/` folder next to the binary.
- **Controls:** Same Keyboard & Mouse layout as Windows (pixel-delta right-click camera orbit, calibrated wheel zoom, `Esc` edge-triggered menu, `F11` / `Alt+Enter` fullscreen, plus automatic SDL2 GameController support).

---

### 4. Sony PSP (`Micropolis360.iso`)
- **How it works:** A native homebrew UMD ISO image (`MICR00360`, `PSP_SYSTEM_VER=3.90`, built with `mkisofs -iso-level 4 -xa -N -d` without `;1` version suffixes for real-hardware `isofs.prx` compatibility). Runs at **333 MHz** using the PSP `sceGu`/`sceGum` VFPU pipeline (`480×272`), swizzled mipmapped textures, a dedicated night-window atlas, an LRU chunk cache, and pure-`float` sine LUT `44.1 kHz` audio.
- **Installation:** Copy `Micropolis360.iso` to `ms0:/ISO/Micropolis360.iso` on your PSP-1000/2000/3000/Go (CFW — UMD ISO mode: `Inferno` or `Sony NP9660`) or open it directly in **PPSSPP**.
- **Saves:** Redirected automatically from read-only `disc0:` to `ms0:/PSP/SAVEDATA/MICROPOLIS360/` (with `ef0:` fallback for PSP Go internal storage).
- **Controls (PSP + Dedicated Camera Mode):**
  - `Analog` / `D-Pad`: Move cursor (**or orbit/tilt 3D camera when `CAMERA` mode is active**)
  - **Tap `SELECT`**: Toggle persistent **`CAMERA` mode** (shown as a cyan **`CAMERA`** badge in the top-right corner — while active, `Analog`/`D-Pad` rotate & tilt the 3D camera and `L`/`R` zoom in/out with no need to hold any button!)
  - **Hold `SELECT` + `Analog` / `D-Pad` / `L` / `R`**: Momentary camera orbit & zoom
  - **`SELECT` + `O`**: Cycle data overlay maps
  - **`SELECT` + `△`**: Cycle camera preset
  - **`SELECT` + `□`**: Cycle simulation speed
  - `L` / `R`: Previous / next tool (when not in `CAMERA` mode)
  - `X` (Cross): Build / Confirm
  - `O` (Circle): Bulldozer / Back
  - `□` (Square): Inspect tile (Query)
  - `△` (Triangle): Toggle category drawer
  - `Start`: Pause menu

---

## Shared Cross-Platform Improvements
- Moving the camera manually automatically exits the *Cinematic* auto-orbit preset so player input always wins.
- `0.14 s` menu/drawer toggle debounce prevents accidental double-toggles across all platforms.
- Clean build-state reset when releasing the build button.

---

## Building from Source

### Xbox 360 (`xsdk`, WSL Ubuntu 22.04)
```bash
cmake -S . -B /root/micropolis360-build -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=/root/xsdk/cmake/xsdk.cmake \
  -DXSDK_TOOLCHAIN=/root/xsdk-gcc \
  -DXSDK_GLSLANG=/usr/bin/glslangValidator \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build /root/micropolis360-build
```

### Windows x64 Portable (MSVC 2022 Community)
```powershell
powershell -ExecutionPolicy Bypass -File tools/build_win64.ps1
```
Outputs `dist/Micropolis360_Portable.exe`.

### Linux x64 Portable (GCC + SDL2 + OpenGL)
```bash
sudo apt install libsdl2-dev libgl1-mesa-dev
bash tools/build_linux.sh
```
Outputs `dist/MicropolisLinux_x64`.

### Sony PSP (`pspdev` v20241031, WSL Ubuntu 22.04)
```bash
# Optional: regenerate offline PSP asset pack
python3 tools/build_psp_assets.py

# Build bootable ISO-9660 XA image (MICR00360, no ;1 suffixes)
bash tools/build_psp.sh
```
Outputs `dist/psp/ISO/Micropolis360.iso`.

---

## Documentation
- [MANUALE.md](MANUALE.md) — Quick-start manual (Italian)
- [ASSETS_LICENSES.md](ASSETS_LICENSES.md) — Full CC0 / SIL OFL 1.1 asset & font catalog
- [RELEASE_NOTES.md](docs/RELEASE_NOTES.md) — v1.0.0 release summary
- [README_IT.md](README_IT.md) — Historical Xbox 360 build notes (Italian)

---

## Repository Layout

```text
├── engine/              # Original MicropolisCore simulation (C++, GPLv3)
├── src/                 # Shared app, Xbox 360 / Win32 D3D11 / PSP sceGu renderers, UI, audio
│   ├── generated/       # Compiled binary assets (atlases, 3D models, monster, Selawik OFL font, cities, SFX)
│   └── shaders/         # Xbox 360 GLSL shaders (Xenos)
├── tools/               # Build & offline asset pipeline scripts (Python, PowerShell, Bash)
├── host_tests/          # Headless Linux simulation tests & preview tools
├── docs/                # Unified game poster, real screenshots, and release notes
├── MANUALE.md           # Quick-start manual (Italian)
├── README_IT.md         # Historical Xbox 360 build notes (Italian)
├── ASSETS_LICENSES.md   # Full CC0 / SIL OFL 1.1 asset & font catalog
└── LICENSE              # GNU General Public License v3.0
```

---

## License & Credits

- **Core engine:** Derived from [`SimHacker/micropolis`](https://github.com/SimHacker/micropolis) (*Will Wright / Don Hopkins / Electronic Arts Inc.*), distributed under **GNU General Public License v3.0** ([LICENSE](LICENSE)), including **Section 7 additional terms**.
- **UI font:** [Selawik 1.01](https://github.com/microsoft/Selawik) by Microsoft Corporation, licensed under **SIL Open Font License 1.1**.
- **3D models, textures & HDRIs:** CC0 / open resources documented individually in [ASSETS_LICENSES.md](ASSETS_LICENSES.md).
- **Educational port & AI assistance:** Created by [Garage Zero Lab](https://github.com/garagezerolab) with the assistance of **Gemini AI**.
