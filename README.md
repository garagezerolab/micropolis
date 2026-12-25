<div align="center">

<img src="docs/locandina.png" alt="Micropolis 360 Poster" width="320" />

# Micropolis 360

**Porting 3D HD di [SimHacker/micropolis](https://github.com/SimHacker/micropolis) per Xbox 360, Windows x64 Portatile e Sony PSP**

Realizzato da **[Garage Zero Lab](https://github.com/garagezerolab)** · Licenza **GNU GPLv3**

![Platforms](https://img.shields.io/badge/piattaforme-Xbox%20360%20%7C%20Windows%20x64%20%7C%20PSP-0ea5e9)
![License](https://img.shields.io/badge/licenza-GPLv3-green)
![Engine](https://img.shields.io/badge/motore-MicropolisCore%20C%2B%2B-orange)

[Scarica (Releases)](https://github.com/garagezerolab/micropolis-360/releases) · [Manuale Rapido](MANUALE.md) · [Licenze Asset](ASSETS_LICENSES.md)

</div>

---

## Panoramica

**Micropolis 360** porta il classico motore di simulazione urbana open-source **`MicropolisCore`** (Will Wright / Don Hopkins) in un mondo **3D diorama** moderno, mantenendo al 100% le meccaniche, il bilanciamento, le **24 città classiche** e gli **8 scenari originali**.

### Caratteristiche principali
- **48 modelli 3D** (grattacieli in vetro e Art-Deco, edifici commerciali/residenziali, fabbriche con ciminiere, stazioni, ospedale, stadio, porto, aeroporto, torri ponte, veicoli, treni, aerei, elicotteri, navi e alberi scolpiti).
- **Mostro gigante 3D animato** (10 keyframe) e **tutti i 6 disastri originali** (*Incendio, Alluvione, Tornado, Terremoto, Attacco del Mostro, Fusione Nucleare*) con ripresa automatica dalla pausa e salto camera sull'evento.
- **Ciclo Giorno / Tramonto / Notte** con finestre illuminate calde, fiumi con sponde sagomate, foschia atmosferica e montagne all'orizzonte.
- **Audio integrato**: 35 effetti sonori originali Micropolis + synth pad ambient.
- **Interfaccia bilingue IT / EN** con minimappa live, mappe dati/overlay, grafici storici (10/120 anni), bilancio, valutazione, ispettore cella e **4 slot di salvataggio**.
- **Single-file self-contained** su ogni piattaforma (nessun file esterno richiesto per avviare il gioco).

---

## Screenshot

| Xbox 360 (Giorno) | Xbox 360 (Notte) |
| :---: | :---: |
| ![Xbox 360 Giorno](docs/screenshots/xbox360_day.png) | ![Xbox 360 Notte](docs/screenshots/xbox360_night.png) |

| Windows x64 Portatile (DirectX 11, 4× MSAA) | Sony PSP (Titolo — `480×272`) |
| :---: | :---: |
| ![Windows Portable](docs/screenshots/windows_portable.png) | ![PSP Title](docs/screenshots/psp_title.png) |

| Sony PSP (Gameplay) |
| :---: |
| ![PSP Gameplay](docs/screenshots/psp_gameplay.png) |

---

## Download & Installazione

Scarica gli eseguibili pronti dalla sezione **[Releases](https://github.com/garagezerolab/micropolis-360/releases)**:

| Piattaforma | File | Installazione | Salvataggi |
| :--- | :--- | :--- | :--- |
| **Xbox 360** *(RGH / JTAG / Xenia)* | `micropolis360.xex` | Copia in `Hdd1:\Games\Micropolis360\` e avvia da Aurora/Freestyle/XeXMenu | `game:\saves\` |
| **Windows 64-bit Portatile** | `Micropolis360_Portable.exe` | Copia il singolo `.exe` ovunque e avvialo (DirectX 11, nessuna installazione) | `saves\` accanto all'`.exe` |
| **Sony PSP** *(CFW / PPSSPP)* | `Micropolis360.iso` | Copia in `ms0:/ISO/Micropolis360.iso` (modalità UMD ISO: `Inferno` o `Sony NP9660`) | `ms0:/PSP/SAVEDATA/MICROPOLIS360/` |

Per la tabella comandi completa (Controller Xbox, Tastiera/Mouse e Sony PSP con modalità `CAMERA`) consulta [MANUALE.md](MANUALE.md).

### Controlli e miglioramenti ergonomici recenti
- **Sony PSP — Modalità Camera 3D:** premi rapidamente **`SELECT`** per attivare/disattivare la modalità **CAMERA** (badge `CAMERA` visibile in alto a destra): mentre è attiva, `Analog` / `D-Pad` ruotano e inclinano la visuale 3D e `L` / `R` regolano lo zoom senza dover tenere premuto alcun tasto. Anche tenere premuto `SELECT` funziona come scorciatoia temporanea; **`SELECT + O`** cicla le mappe dati/overlay, **`SELECT + △`** cambia preset camera e **`SELECT + □`** cambia velocità simulazione.
- **Windows x64 — Mouse fluido e menu stabili:** rotazione con tasto destro basata su delta pixel diretto (fluida e indipendente dagli FPS) e zoom rotellina calibrato (`±2.2` per tacca). Corretto l'auto-repeat di Windows su `WM_KEYDOWN` e la gestione di `Esc`, così menu, cassetto categorie e overlay non si aprono/chiudono più accidentalmente tenendo premuto un tasto.
- **Tutte le piattaforme:** muovere la camera manualmente esce automaticamente dal preset *Cinematica*, debounce `0.14s` sui toggle menu e reset pulito dello stato di costruzione al rilascio del tasto.

---

## Compilazione dai sorgenti

### Xbox 360 (`xsdk`, WSL Ubuntu 22.04)
```bash
cmake -S . -B /root/micropolis360-build -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=/root/xsdk/cmake/xsdk.cmake \
  -DXSDK_TOOLCHAIN=/root/xsdk-gcc \
  -DXSDK_GLSLANG=/usr/bin/glslangValidator \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build /root/micropolis360-build
```

### Windows x64 Portatile (MSVC 2022 Community)
```powershell
powershell -ExecutionPolicy Bypass -File tools/build_win64.ps1
```
Genera `dist/Micropolis360_Portable.exe` con CRT statico (`/MT`), Direct3D 11, `4× MSAA`, audio WinMM, XInput e Mouse/Tastiera.

### Sony PSP (`pspdev` v20241031, WSL Ubuntu 22.04)
```bash
# Se rigeneri gli asset PSP offline:
python3 tools/build_psp_assets.py

# Compila Micropolis360.iso (ISO-9660 XA senza suffissi ;1):
bash tools/build_psp.sh
```
Genera `dist/psp/ISO/Micropolis360.iso`.

---

## Struttura del repository

```text
├── engine/              # Motore originale MicropolisCore (C++, GPLv3)
├── src/                 # App condivisa, renderer Xbox 360, Win32 D3D11, PSP sceGu, UI, audio
│   ├── generated/       # Asset binari compilati (atlanti, modelli 3D, mostro, font Selawik OFL, città, SFX)
│   └── shaders/         # Shader GLSL per Xbox 360 (Xenos)
├── tools/               # Script di build e pipeline asset (Python, PowerShell, Bash)
├── host_tests/          # Test di simulazione e preview rendering su host Linux
├── docs/                # Locandina e screenshot showcase
├── MANUALE.md           # Manuale rapido IT (tutte le piattaforme)
├── README_IT.md         # Note storiche build Xbox 360
├── ASSETS_LICENSES.md   # Elenco completo e licenze (CC0) degli asset 3D/texture
└── LICENSE              # GNU General Public License v3.0
```

---

## Licenza e crediti

- **Motore e codice:** derivato da [`SimHacker/micropolis`](https://github.com/SimHacker/micropolis) (*Will Wright / Don Hopkins / Electronic Arts Inc.*), distribuito secondo **GNU General Public License v3.0** ([LICENSE](LICENSE)), inclusi i **termini aggiuntivi della Sezione 7**.
- **Font UI:** [Selawik](https://github.com/microsoft/Selawik) di Microsoft Corporation, licenza **SIL Open Font License 1.1**.
- **Asset 3D e texture:** risorse CC0 / pubbliche documentate singolarmente in [ASSETS_LICENSES.md](ASSETS_LICENSES.md).
- **Porting HD 3D, Windows Portatile e Sony PSP:** [Garage Zero Lab](https://github.com/garagezerolab).
