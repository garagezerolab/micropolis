# Micropolis 360 — v1.0.0 (Garage Zero Lab)

Prima release pubblica multipiattaforma di **Micropolis 360**, porting 3D HD di `SimHacker/micropolis` (`MicropolisCore`, GPLv3).

## Asset da allegare alla GitHub Release
| File | Percorso locale | Descrizione |
| :--- | :--- | :--- |
| `micropolis360.xex` | `dist/micropolis360.xex` | Eseguibile nativo **Xbox 360** (RGH/JTAG/Xenia), self-contained |
| `Micropolis360_Portable.exe` | `dist/Micropolis360_Portable.exe` | **Windows x64 Portatile** (DirectX 11, 4× MSAA, solo DLL di sistema) |
| `Micropolis360.iso` | `dist/psp/ISO/Micropolis360.iso` | **Sony PSP** UMD ISO-9660 XA homebrew (100% open-source GPLv3, `PSP_SYSTEM_VER=3.90`) |
| `locandina_micropolis360.png` | `dist/locandina_micropolis360.png` | Locandina promozionale ufficiale (864×1152) |

## Novità incluse
- **48 modelli 3D** ottimizzati, alberi scolpiti, fiumi e ponti rimasterizzati, traffico vivente, aerei, elicotteri, navi e treni.
- **Mostro gigante 3D animato** e tutti i **6 disastri originali** con salto automatico camera e ripresa dalla pausa.
- **Font UI libero** [Selawik](https://github.com/microsoft/Selawik) (SIL Open Font License 1.1).
- **Ciclo Giorno/Tramonto/Notte**, finestre illuminate notturne e foschia atmosferica.
- **24 città classiche**, **8 scenari**, **35 SFX originali** + synth ambient, UI bilingue **IT/EN**, 4 slot di salvataggio.
- **Sony PSP**: rendering nativo `sceGu`/`sceGum` (`480×272`, 333 MHz), texture swizzled mipmapped, atlante notturno dedicato, audio `44.1 kHz` con LUT seno `float` puro, **modalità Camera 3D toggle con tap `SELECT`** (badge `CAMERA` a schermo), compatibile con PSP-1000/2000/3000/Go e PPSSPP.
- **Windows x64**: orbita camera con tasto destro a delta pixel fluido, zoom rotellina calibrato, fix auto-repeat `WM_KEYDOWN` e `Esc` edge-triggered per menu stabili senza aperture/chiusure rapide.
