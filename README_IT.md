# Micropolis 360 — Edizione HD 3D per Xbox 360

Porting potenziato in **3D HD (1280×720)** di [`SimHacker/micropolis`](https://github.com/SimHacker/micropolis) (motore originale di Will Wright / Don Hopkins), compilato come eseguibile **Xbox 360 `.xex` nativo** tramite `xsdk` (GCC 15.3.0 `powerpc-xsdk-elf` + shader GLSL compilati per GPU Xenos con `xost`).

> **Nota sulla licenza (GPLv3):** Questa è una versione modificata e portata per Xbox 360 di Micropolis, distribuita secondo i termini della GNU GPLv3 (vedi `LICENSE_GPLv3.txt`) e i termini aggiuntivi della Sezione 7 (nessun uso del marchio *SimCity*).

## Novità e miglioramenti principali
- **Grafica 3D Diorama su GPU Xenos (720p widescreen, letterbox automatico 4:3):**
  - Edifici 3D distinti e architettonicamente dettagliati per ogni tipo di zona e struttura (villette con tetti spioventi, palazzi residenziali, grattacieli in vetro a gradini con antenne e luci di segnalazione, fabbriche con ciminiere e silos, centrale a carbone, centrale nucleare con torri iperboliche, stadio con campo a strisce e riflettori, porto con container e gru, aeroporto con pista e torre di controllo, ospedale, chiese, pompieri, polizia, parchi con fontane, ponti, ferrovie, piloni elettrici con cavi).
  - **Ciclo Giorno / Tramonto / Notte in tempo reale** con cielo dinamico, foschia atmosferica, riflessi sull'acqua animata e **finestre illuminate calde/fredde di notte**.
  - **Sprite 3D e particelle:** treni, navi, elicotteri, aerei con ombra a terra, tornado, mostro, esplosioni, fumo dalle ciminiere, vapore nucleare, scintille e polvere durante costruzione/demolizione.
  - **Atlas procedurale 512×512** (erba, sabbia, asfalto, mattoni, tegole, metallo ondulato, facciate vetrate, acqua, campo sportivo, ghiaia ferroviaria) e **20 icone vettoriali 48×48**.
- **100% self-contained in un unico `.xex` (~3,4 MB):**
  - Tutte le **24 città classiche** integrate (Kyoto, Haight, Yokohama, Kowloon, Bluebird, Radial, ecc.).
  - Tutti gli **8 scenari classici** integrati (Dullsville 1900, San Francisco 1906, Hamburg 1944, Bern 1965, Tokyo 1957, Detroit 1972, Boston 2010, Rio de Janeiro 2047).
  - **35 effetti sonori originali Micropolis** (compressi in G.711 µ-law, endian-safe) con panning stereo in base alla posizione della camera + **tappeto musicale synth ambient** morbido a 48 kHz / 6 canali.
  - **Interfaccia moderna IT / EN** (rileva automaticamente la lingua della console; modificabile in *Opzioni*) con font Segoe UI antialiased completo di accenti italiani, minimappa live interattiva, indicatori RCI, ticker notizie, pannelli Bilancio, Valutazione, Grafici storici (10/120 anni), Ispettore Zolla, Disastri e 4 slot di salvataggio (`game:\saves\`).

## Installazione su Xbox 360 (RGH / JTAG)
1. Copia `dist/micropolis360.xex` (rinominabile in `default.xex` se vuoi lanciarlo da Aurora/Freestyle) in una cartella sull'HDD o USB della console, es. `Hdd1:\Games\Micropolis360\`.
2. Avvia `micropolis360.xex` dalla dashboard (Aurora / Freestyle / XeXMenu). Non serve copiare file aggiuntivi: tutti gli asset sono inclusi nel `.xex`.
3. I salvataggi vengono creati automaticamente in `game:\saves\`.

## Comandi Controller Xbox 360
| Tasto | Azione |
|---|---|
| **LS / D-Pad** | Muovi cursore (relativo alla camera) |
| **RS** | Ruota / inclina la camera |
| **LT / RT** | Zoom indietro / avanti |
| **Click RS** | Cambia preset camera (*Diorama 3D / Isometrica / Dall'Alto HD / Panoramica*) |
| **Click LS** | Cicla velocità simulazione (*Pausa / 1× / 2× / 3×*) |
| **A** | Costruisci / Trascina strade, binari, linee elettriche, bulldozer |
| **B** | Passa rapidamente al Bulldozer (o Indietro nei menu) |
| **X** | Ispeziona cella (Ispettore Zona) |
| **LB / RB** | Scorri strumenti nella barra inferiore |
| **Y** | Apri / chiudi cassetto rapido categorie |
| **Back** | Cicla mappe di sovrapposizione (Energia, Popolazione, Valore, Criminalità, Inquinamento, Traffico, Copertura Vigili/Polizia, Crescita) |
| **Start** | Menu pausa (Bilancio, Valutazione, Grafici, Disastri, Salva/Carica, Opzioni) |

## Ricompilazione
```bash
# In WSL Ubuntu 22.04 (con /root/xsdk e /root/xsdk-gcc installati):
cmake -S . -B /root/micropolis360-build -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=/root/xsdk/cmake/xsdk.cmake \
  -DXSDK_TOOLCHAIN=/root/xsdk-gcc \
  -DXSDK_GLSLANG=/usr/bin/glslangValidator \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build /root/micropolis360-build
```
