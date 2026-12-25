# Micropolis 360 — v1.0.0 (Garage Zero Lab)

First public multi-platform release of **Micropolis 360**, an open-source 3D diorama port of `SimHacker/micropolis` (`MicropolisCore`, GPLv3).

## Release Assets
| File | Platform | Description |
| :--- | :--- | :--- |
| `micropolis360.xex` | **Xbox 360** *(RGH / JTAG / Xenia)* | Native PPC self-contained executable (`1280×720`, direct-to-eDRAM 2-pass Xenos renderer) |
| `Micropolis360_Portable.exe` | **Windows x64 Portable** | Single-file executable (DirectX 11, `4× MSAA`, static CRT, XInput + Mouse/Keyboard) |
| `Micropolis360.iso` | **Sony PSP** *(CFW / PPSSPP)* | Bootable UMD ISO-9660 XA homebrew image (`MICR00360`, `PSP_SYSTEM_VER=3.90`, no `;1` suffixes) |
| `locandina_micropolis360.png` | **All platforms** | Official unified English promotional poster |

## Highlights
- **48 3D models**, sculpted trees, shaped riverbanks & bridges, animated traffic, planes, helicopters, ships, and trains.
- **Animated 3D giant monster** (10 keyframes) and **all 6 original disasters** with auto-unpause and camera focus.
- **Day / Sunset / Night cycle**, warm night windows, and atmospheric mountain haze.
- **24 classic cities**, **8 classic scenarios**, **35 original SFX** + ambient synth, bilingual **EN/IT** UI with **Selawik 1.01 (SIL OFL 1.1)** font, and 4 save slots.
- **Sony PSP:** native `sceGu`/`sceGum` (`480×272`, 333 MHz), swizzled mipmaps, night atlas, pure-`float` LUT `44.1 kHz` audio, and **toggleable `CAMERA` mode (`SELECT` tap)** with visible on-screen badge.
- **Windows x64:** smooth pixel-delta right-click camera orbit, calibrated wheel zoom, and fixed `WM_KEYDOWN` auto-repeat + edge-triggered `Esc` so menus never flicker.
