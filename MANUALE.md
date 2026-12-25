# Micropolis — Manuale Rapido

Porting 3D in alta definizione del classico **Micropolis**, con simulazione originale `MicropolisCore`, illuminazione giorno/notte, alberi e fiumi rimasterizzati e disastri 3D (incluso **Mostro Gigante**), disponibile per **Xbox 360**, **Windows 64-bit Portatile** e **Sony PSP**.

---

## 1. Avvio rapido

- **Xbox 360**: copia `dist/micropolis_xbox360.xex` in una cartella della console e avvialo da dash/launcher. Salvataggi in `game:\saves`.
- **Windows 64-bit Portatile**: copia il singolo file `dist/Micropolis_Windows_x64.exe` in qualsiasi cartella e avvialo (DirectX 11, nessuna installazione). Salvataggi in `saves\` accanto all'`.exe`.
- **Linux 64-bit Portatile**: rendi eseguibile `dist/Micropolis_Linux_x64` (`chmod +x`) e avvialo (SDL2 + OpenGL). Salvataggi in `saves/` accanto al binario.
- **Sony PSP** *(PSP-1000/2000/3000/Go con CFW o PPSSPP)*: copia `Micropolis_PSP.iso` in `ms0:/ISO/Micropolis_PSP.iso` (modalità UMD ISO: `Inferno` o `Sony NP9660`). Salvataggi in `ms0:/PSP/SAVEDATA/MICROPOLIS360/`.

---

## 2. Comandi essenziali

| Azione | Controller Xbox | Tastiera & Mouse (Windows) | Sony PSP |
| :--- | :--- | :--- | :--- |
| Muovi cursore / camera | `LS` o `D-Pad` | `WASD` o `Frecce` | `Analog` o `D-Pad` |
| Costruisci / Conferma | `A` | `Click sx` (trascina) / `Invio` / `Spazio` | `X` (Croce) |
| Annulla / Bulldozer | `B` | `Click dx` rapido / `Backspace` | `O` (Cerchio) |
| Ruota / Inclina camera | `RS` | `Click dx` trascina / `Q` `E` | Tap `SELECT` *(toggle `CAMERA`)* o tieni `SELECT` + `Analog / D-Pad` |
| Zoom | `LT` / `RT` | Rotellina / `+` `-` | In `CAMERA` (o `SELECT +`) `L / R` |
| Cambia strumento | `LB` / `RB` | `[` / `]` | `L` / `R` |
| Cambia categoria | `Y` | `Tab` / `Y` | `△` (Triangolo) |
| Ispeziona cella | `X` | `I` / `X` | `□` (Quadrato) |
| Mappe dati / Overlay | `Back` | `O` / `M` | `SELECT + O` |
| Preset camera | Click `RS` | `C` | `SELECT + △` |
| Velocità simulazione | Click `LS` | `P` / `F` | `SELECT + □` |
| Menu pausa | `Start` | `Esc` | `Start` |
| Schermo intero | — | `F11` / `Alt + Invio` | — |

---

## 3. Guida in 5 passi

1. **Scegli una modalità**: avvia una *Nuova Città*, uno degli **8 scenari** o una delle **24 città classiche**.
2. **Energia e trasporti**: costruisci una centrale elettrica e collega le zone con linee elettriche, strade o ferrovie.
3. **Zone R / C / I**: traccia zone *Residenziali*, *Commerciali* e *Industriali* seguendo la barra della domanda in alto.
4. **Servizi e bilancio**: aggiungi polizia, pompieri, stadi e porti man mano che la città cresce; regola tasse e finanziamenti dal menu bilancio.
5. **Monitora e ottimizza**: usa le mappe dati (`Back` / `O` / `M` / tap `SELECT`) per controllare energia, traffico, inquinamento e crimine.

---

## 4. Controllo Disastri

Apri `Start` (Xbox / PSP) o `Esc` (Windows) → **Controllo Disastri** per scatenare i disastri originali:

- **Incendio**
- **Alluvione**
- **Tornado**
- **Terremoto**
- **Attacco del Mostro** (modello 3D animato)
- **Fusione Nucleare** *(richiede almeno una centrale nucleare in città)*

> Alla selezione, la pausa viene tolta automaticamente e la telecamera si sposta sull'evento.

---

## 5. Opzioni, Salvataggi e Licenze

- **4 slot di salvataggio** con compatibilità completa.
- **Lingua** (Italiano / Inglese), **ciclo giorno/notte** e **audio** regolabili dalle opzioni.
- **Motore e asset**: simulazione basata su `MicropolisCore` (GPLv3); dettagli e licenze degli asset 3D/texture (CC0) in [ASSETS_LICENSES.md](ASSETS_LICENSES.md).
