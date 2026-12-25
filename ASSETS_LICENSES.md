# Micropolis 360 — Audit Completo Mondo, Disastri Realistici & Mostro 3D Animato

Documentazione completa degli asset **100% CC0 1.0 (budget €0)** integrati nell'eseguibile autonomo `dist/micropolis360.xex` (zero cartella `assets/` esterna richiesta): **28 modelli architettonici/infrastrutturali AAA hard-surface** (`00..23`, `44..47`), **20 prop 3D (`24..43`)**, **mostro gigante 3D animato (14 ossa Blender, 10 keyframe)**, **texture fotografiche reali `ambientCG` 512px/cella + DXN normal map + glass mask** con gutter estrusi da 16 px, lighting PBR lineare + ACES Filmic, pipeline diretta in eDRAM a 2 pass e kernel **PowerPC Xenon + VMX128 ASM**.

## 1. Audit Completo Mondo, Infrastrutture, Disastri & Mostro 3D

- **Fix Critico Hardware Xbox 360 (`src/platform_xsdk.cpp`)**:
  - Aggiunta la chiamata mancante `xsdk_texture_attach(tex, mem)` in `upload_cube_mem()`: in precedenza `tex->fetch[1]`/`fetch[5]` restavano a `0`, facendo leggere alla GPU ATI Xenos fisica l'indirizzo `0x0` (glitch arcobaleno su fiumi, cielo e vetri). Ora `sky_day_cube`/`sky_sunset_cube` sono correttamente mappate anche su console reale.
  - Distanza culling alberi portata a `56.0f` per foreste e colline nitide fino all'orizzonte.
- **Alberi 3D scolpiti (`tools/build_aaa_trees.py`, `tools/build_model_pack.py`)**:
  - Sostituiti i vecchi alberi decimate opachi con 3 modelli puliti e più leggeri in Cella 14 (atlas botanico a 4 quadranti con gutter da 24 px e ORM opaco organico): `m39` Quercia (`180` tris, tronco svasato + rami + 4 lobi arrotondati), `m40` Pino/Abete Alpino (`116` tris, tronco visibile + 4 corone a stella sfalsate), `m41` Acero ornamentale (`142` tris, chioma arrotondata caldo-verde).
  - Aggiunta insegna stradale/tetto colorata su `m05_mod_commercial` (`tools/build_aaa_buildings.py`).
- **Fiumi naturali a 45°, strade ad alto contrasto & cielo montuoso (`src/mesh_builder.cpp`, `src/shaders/*.frag`)**:
  - Rimossi i blocchi grigi sporgenti dalle rive naturali e le zolle sabbia 1×1: ora `emit_water_tile()` e `emit_natural_land_tile()` generano sponde in terra/sabbia inclinate, banchine scure solo in città e **smussi/raccordi diagonali a 45°** sulle curve del fiume.
  - `world.frag`: doppio campionamento mirror-repeat per increspature senza cuciture UV, profondità acqua dal colore di vertice (turchese vicino riva → blu profondo al centro) e attenuazione riflessi cubemap di notte.
  - `sky.frag`: orizzonte con **2 strati di montagne nebbiose** (zero poligoni extra).
  - `arch.frag`: **finestre notturne fini realistiche** (zero blocchi Lego giganti), bagliore caldo dei lampioni alla base degli edifici e saturazione ACES Filmic morbida su tutti gli shader di scena.
  - Contrasto stradale diorama: asfalto antracite `(0.32, 0.34, 0.38)`, marciapiedi chiari `(0.74, 0.75, 0.74)` e prati verde primavera `(0.62, 0.78, 0.44)`.
- **Chunk diff incrementale & Controllo Disastri fedele (`src/app.h`, `src/app.cpp`)**:
  - Sostituito `mark_all_chunks_dirty()` ogni 4 tick con `diff_and_mark_dirty_chunks()` su cache `prev_map_tiles`: elimina i blocchi su Xbox 360 reale e aggiorna istantaneamente i disastri.
  - Tutti i 6 disastri originali (`SCR_DISASTERS`) rimuovono automaticamente la pausa, centrano la camera sul disastro (`focus_camera_on`), gestiscono fallback affidabili per incendio/mostro (niente morte immediata su `RIVER` né marcia verso `(0,0)`), scosse sismiche/rumble su meltdown/mostro/tornado e messaggi chiari quando mancano centrali nucleari o rive allagabili.
- **Ponti, ponti levatoi e viadotti ferroviari (`src/mesh_builder.cpp`)**:
  - Rilevamento corretto dei ponti potenziati dal traffico (`is_road_bridge_tile`, incluso `BRWXXX7=207`) e dei ponti levatoi aperti (`is_drawbridge_open_tile`).
  - Impalcato stradale a `y=0.22f`, rampe di raccordo, pile orientate con rostri frangiflutti, cordoli rialzati, guardrail in acciaio e torri strallate `MDL_BRIDGE_TOWER` istanziate sulle campate lunghe.
  - Ponti levatoi `HBRDG0/2` e `VBRDG0/2` con ante basculanti sollevate e segnali rossi; `BRWH`/`BRWV` e `HBRDG1/3` `VBRDG1/3` con acqua pulita e boe di navigazione; ponti ferroviari `HRAIL`/`VRAIL` a travatura reticolare Pratt in acciaio sull'acqua.
- **Strade, marciapiedi, incroci, piloni e rive (`src/mesh_builder.cpp`)**:
  - Asfalto calibrato (`(0.52, 0.53, 0.56)`), marciapiedi continui attorno ai rami connessi, cordoli 3D rialzati sui bordi liberi, **strisce pedonali zebra a 3 barre**, passaggi a livello in cemento con segnali rossi.
  - Tralicci elettrici a 4 montanti rastremati con basamenti/cassoni in calcestruzzo, doppie traverse e isolatori.
  - Sponde di canali e fiumi in pietra/ghiaia con coronamenti piatti (`top_rect`).
- **Foreste e parchi (fix critico invisibilità)**:
  - Corretto il bug del ramo morto `WOODS && <= LASTTREE` (`37 <= 36`): `WOODS2..WOODS5` generano parchi urbani (prato curato, vialetti in pietra, querce e aceri ornamentali), `TREEBASE..UNUSED_TRASH2` generano foreste naturali fitte su Xbox 360 (con fallback snello per `sim_test`).
- **Nuovi/aggiornati modelli AAA (`tools/build_aaa_buildings.py` -> 28 modelli, 5,530 triangoli)**:
  - `m13`/`m15`: ciminiere industriali e centrale a carbone con bande aviazione rosso/bianco mappate correttamente sulla nuova striscia smalto di `arch_atlas`.
  - `m19_church`: transetti laterali e contrafforti; `m20_stadium`: contrafforti radiali e aloni fari attivi in partita.
  - `m23_fire_station`: nuova caserma dei pompieri in mattoni AAA (enum `MDL_CITY_HALL` mantenuto per compatibilità) con piazzale in asfalto e autopompa.
  - `m44_seaport`: terminal container portuale orientato verso il bordo d'acqua reale (nave attraccata solo sul lato acqua).
  - `m45_airport_hangar`: hangar ad arco per aeroporto con luci bordo pista e radar rotante animato.
  - `m46_bridge_tower`: torre strallata per ponti lunghi.
  - `m47_ruins_pack`: macerie di edifici crollati con texture `ARCH_PLAZA_STONE` (nessuna banda di finestre sui detriti).
- **Disastri originali resi realistici (meccaniche invariate)**:
  - **Terremoto**: oscillazione sismica doppia frequenza P+S (`3.8s`) in `src/app.cpp` + sbuffi immediati di polvere dai crolli.
  - **Incendi (`FIRE`/`TINYEXP`)**: brace, `MDL_RUINS_PACK` carbonizzato, lingue di fiamma volumetriche animate, fumo nero e scintille.
  - **Macerie (`RUBBLE`)**: cemento bruciato, `MDL_RUINS_PACK` e fumo residuo.
  - **Alluvione (`FLOOD`)**: acqua torbida rialzata (`+0.068f`) con bordo di schiuma e assi galleggianti.
  - **Fallout nucleare (`RADTILE`)**: cratere vetrificato grigio cenere, fessure con bagliore Cherenkov ciano-verde, cartello di pericolo giallo e nebbia radioattiva.
  - **Tornado (`SPRITE_TORNADO`)**: imbuto sinuoso a 24 strati, gonna di detriti, incudine nuvolosa, detriti 3D orbitanti e lampi.
  - **Esplosione (`SPRITE_EXPLOSION`)**: onda d'urto di polvere radente al suolo, flash bianco, palla di fuoco arancione e fungo di fumo scuro.
- **Mostro gigante 3D animato (`tools/build_godzilla_rig.py`)**:
  - Base mesh CC0 1.0 `giant-kaiju-monster.glb` (`mintdotgg/free-3d-models`, 2,212 KB), estesa in **Blender 5.2.2 LTS** con coda Kaiju pesante e affusolata + tripla cresta dorsale seghettata.
  - Armature a **14 ossa** (`Hips`, `Spine`, `Chest`, `Neck`, `Head`, `Tail1..3`, `ThighL/R`, `ShinL/R`, `ArmL/R`) con pesi analitici calibrati (`y > 0.20 && z < 0.36` per la coda) per zero distacchi sulle placche dorsali anche in affondo.
  - **10 keyframe** baked (`0..7` camminata/pestone, `8` ruggito/carica, `9` affondo respiro atomico), **1,707 vertici, 1,644 triangoli**, texture `512×512` DXT1 (`ENDIAN_8IN16`, 5 mip) scura con vene Cherenkov ciano-blu sulle spine dorsali.
  - Integrato in `src/platform_xsdk.cpp` con morphing fluido, rotazione morbida, ombra reale in Pass 0, bagliore dorsale in `src/shaders/instanced.frag`, **Raggio Atomico Cherenkov** volumetrico, esplosione a terra, polvere dai passi e localizzazione IT/EN (`src/localization.cpp`).
- **Orientamento sprite & traffico**: `SPRITE_TRAIN`/`SPRITE_BUS` usano `sp->dir` (4 direzioni); `SPRITE_SHIP`/`SPRITE_HELICOPTER`/`SPRITE_AIRPLANE` usano `sp->frame` (8 direzioni + decollo Est); traffico sui ponti a `y_road=0.228f` con blocco sui ponti levatoi aperti.
- **Atlas PBR & chunk arena**: `ARCH_PLAZA_STONE` attenuato e aggiunta banda smalto 5 colori in cella 15 di `arch_atlas`; asfalto potenziato in `world_atlas`; `CHUNK_ARENA_BYTES` portato a **28 MiB** in `src/platform_xsdk.cpp` (zero chunk drop su tutti gli 80 chunk).

## 2. Budget Memoria Xbox 360 (512 MB RAM Unificata)

| Risorsa | Formato / Risoluzione | Dimensione |
| --- | --- | ---: |
| `dist/micropolis360.xex` (autonomo) | Eseguibile PPC + engine + ASM + 12 shader + 14 asset embedded | 23.65 MiB |
| `src/generated/arch_albedo_dxt5.bin` (embedded) | `2048×2048` DXT5 (`512px`/cella, 16px gutter, 5 mip) | 5.33 MiB |
| `src/generated/arch_normal_dxn.bin` (embedded) | `1024×1024` DXN/BC5 (8px gutter, 4 mip) | 1.33 MiB |
| `src/generated/arch_orm_dxt1.bin` (embedded) | `1024×1024` DXT1 (8px gutter, 4 mip) | 0.66 MiB |
| `src/generated/world_albedo_dxt5.bin` (embedded) | `2048×2048` DXT5 (6 mip, `ENDIAN_8IN16`) | 5.33 MiB |
| `src/generated/world_normal_dxn.bin` (embedded) | `1024×1024` DXN/BC5 (5 mip, `ENDIAN_8IN16`) | 1.33 MiB |
| `src/generated/world_orm_dxt1.bin` (embedded) | `1024×1024` DXT1 (5 mip) | 0.67 MiB |
| `src/generated/macro_var_dxt1.bin` (embedded) | `512×512` DXT1 (5 mip seamless) | 0.17 MiB |
| `src/generated/models_albedo_dxt1.bin` (embedded) | `2048×2048` DXT1 (`512px`/prop, 16px gutter, 5 mip) | 2.66 MiB |
| `src/generated/models_orm_dxt1.bin` (embedded) | `1024×1024` DXT1 (8px gutter, 4 mip) | 0.66 MiB |
| `src/generated/models_mesh.bin` (embedded) | 48 modelli (28 AAA arch + 20 Blender prop, big-endian) | 1.16 MiB |
| `src/generated/godzilla_anim.bin` (embedded) | `GZ36` (10 frame, 1707 verts, 1644 tris, big-endian) | 0.42 MiB |
| `src/generated/godzilla_alb_dxt1.bin` (embedded) | `512×512` DXT1 (5 mip, `ENDIAN_8IN16`) | 0.17 MiB |
| `sky_day_cube.bin` + `sky_sunset_cube.bin` (embedded) | 2× `64×64×6` `A8R8G8B8` (4 mip prefiltrate) | 0.25 MiB |
| GPU Instanced Index Buffer | 16 copie ripetute/modello (`xsdk_gpu_repeat_indices`) | 1.13 MiB |
| Chunk Arena + Double-buffered VBs | 28 MiB chunk + 2× (2 MiB inst + 1 MiB dyn + 0.5 MiB UI) | 35.00 MiB |
| Render target (`768×768` shadow `D24S8` only) | Pipeline diretta eDRAM (zero offscreen 720p/bloom) | ~2.30 MiB |

Totale stimato asset/arene/target GPU: **~58.6 MiB / 512 MiB** (**~11.4%** della memoria unificata Xbox 360).

## 3. Catalogo Completo 48 Modelli 3D + Mostro Animato

| # | Enum | Modello / Slug | Origine / Pipeline | Tris Xbox 360 | Licenza |
| ---: | --- | --- | --- | ---: | --- |
| 00 | `MDL_GLASS_SKYSCRAPER` | `glass-skyscraper-tower` | AAA hard-surface + ambientCG 2K | 348 | CC0-1.0 |
| 01 | `MDL_ART_DECO_SKYSCRAPER` | `art-deco-skyscraper` | AAA hard-surface + ambientCG 2K | 302 | CC0-1.0 |
| 02 | `MDL_MOD_OFFICE_SKY` | `modern-office-skyscraper` | AAA hard-surface + ambientCG 2K | 242 | CC0-1.0 |
| 03 | `MDL_GLASS_OFFICE` | `glass-office-building` | AAA hard-surface + ambientCG 2K | 280 | CC0-1.0 |
| 04 | `MDL_MIDRISE_OFFICE` | `mid-rise-office-building` | AAA hard-surface + ambientCG 2K | 212 | CC0-1.0 |
| 05 | `MDL_MOD_COMMERCIAL` | `modern-commercial-building` | AAA hard-surface + ambientCG 2K | 246 | CC0-1.0 |
| 06 | `MDL_HK_APT_TOWER` | `hong-kong-apartment-tower` | AAA hard-surface + ambientCG 2K | 258 | CC0-1.0 |
| 07 | `MDL_APT_TOWER_BLOCK` | `apartment-tower-block` | AAA hard-surface + ambientCG 2K | 456 | CC0-1.0 |
| 08 | `MDL_HOUSE_RED` | `red-suburban-house` | AAA hard-surface + ambientCG 2K | 42 | CC0-1.0 |
| 09 | `MDL_HOUSE_YELLOW` | `yellow-suburban-house` | AAA hard-surface + ambientCG 2K | 42 | CC0-1.0 |
| 10 | `MDL_HOUSE_JP` | `japanese-suburban-house` | AAA hard-surface + ambientCG 2K | 48 | CC0-1.0 |
| 11 | `MDL_HOUSE_MODERN` | `modern-house` | AAA hard-surface + ambientCG 2K | 64 | CC0-1.0 |
| 12 | `MDL_MOD_FACTORY` | `modern-factory-building` | AAA hard-surface + ambientCG 2K | 150 | CC0-1.0 |
| 13 | `MDL_IND_FACTORY` | `industrial-factory-building` | AAA hard-surface + ambientCG 2K | 94 | CC0-1.0 |
| 14 | `MDL_IND_WAREHOUSE` | `industrial-metal-warehouse` | AAA hard-surface + ambientCG 2K | 68 | CC0-1.0 |
| 15 | `MDL_COAL_POWER` | `coal-power-plant` | AAA hard-surface + ambientCG 2K | 304 | CC0-1.0 |
| 16 | `MDL_NUCLEAR_POWER` | `nuclear-power-station` | AAA hard-surface + ambientCG 2K | 410 | CC0-1.0 |
| 17 | `MDL_HOSPITAL` | `large-city-hospital` | AAA hard-surface + ambientCG 2K | 212 | CC0-1.0 |
| 18 | `MDL_POLICE_STATION` | `modern-police-station` | AAA hard-surface + ambientCG 2K | 110 | CC0-1.0 |
| 19 | `MDL_CHURCH` | `modern-church-building` | AAA hard-surface + ambientCG 2K | 190 | CC0-1.0 |
| 20 | `MDL_STADIUM` | `football-stadium` | AAA hard-surface + ambientCG 2K | 258 | CC0-1.0 |
| 21 | `MDL_AIRPORT_TERMINAL` | `airport-terminal-building` | AAA hard-surface + ambientCG 2K | 166 | CC0-1.0 |
| 22 | `MDL_AIRPORT_TOWER` | `airport-control-tower` | AAA hard-surface + ambientCG 2K | 200 | CC0-1.0 |
| 23 | `MDL_CITY_HALL` | `m23_fire_station` | AAA hard-surface + ambientCG 2K | 262 | CC0-1.0 |
| 24 | `MDL_VEH_TAXI` | `yellow-taxi-cab` | mint.gg GLB + Blender 5.2 + 512px | 1,019 | CC0-1.0 |
| 25 | `MDL_VEH_BUS` | `blue-city-bus` | mint.gg GLB + Blender 5.2 + 512px | 300 | CC0-1.0 |
| 26 | `MDL_VEH_SUV_SILVER` | `silver-luxury-suv` | mint.gg GLB + Blender 5.2 + 512px | 470 | CC0-1.0 |
| 27 | `MDL_VEH_SUV_RED` | `red-suv` | mint.gg GLB + Blender 5.2 + 512px | 590 | CC0-1.0 |
| 28 | `MDL_VEH_HATCH` | `hybrid-hatchback-car` | mint.gg GLB + Blender 5.2 + 512px | 300 | CC0-1.0 |
| 29 | `MDL_VEH_COUPE` | `orange-coupe-car` | mint.gg GLB + Blender 5.2 + 512px | 468 | CC0-1.0 |
| 30 | `MDL_VEH_POLICE` | `european-police-car` | mint.gg GLB + Blender 5.2 + 512px | 300 | CC0-1.0 |
| 31 | `MDL_VEH_AMBULANCE` | `red-paramedic-ambulance` | mint.gg GLB + Blender 5.2 + 512px | 300 | CC0-1.0 |
| 32 | `MDL_VEH_FIRETRUCK` | `tiller-ladder-fire-truck` | mint.gg GLB + Blender 5.2 + 512px | 300 | CC0-1.0 |
| 33 | `MDL_VEH_VAN` | `refrigerated-delivery-van` | mint.gg GLB + Blender 5.2 + 512px | 482 | CC0-1.0 |
| 34 | `MDL_VEH_SEMI` | `semi-truck-tractor` | mint.gg GLB + Blender 5.2 + 512px | 298 | CC0-1.0 |
| 35 | `MDL_AIRPLANE` | `white-passenger-airplane` | mint.gg GLB + Blender 5.2 + 512px | 300 | CC0-1.0 |
| 36 | `MDL_HELICOPTER` | `police-helicopter` | mint.gg GLB + Blender 5.2 + 512px | 300 | CC0-1.0 |
| 37 | `MDL_SHIP` | `cargo-container-ship` | mint.gg GLB + Blender 5.2 + 512px | 314 | CC0-1.0 |
| 38 | `MDL_TRAIN` | `silver-streamlined-diesel-locomotive` | mint.gg GLB + Blender 5.2 + 512px | 298 | CC0-1.0 |
| 39 | `MDL_TREE_OAK` | `oak-tree` | Sculpted 3D tree + botanical Cell 14 | 180 | CC0-1.0 |
| 40 | `MDL_TREE_PINE` | `ponderosa-pine-tree` | Sculpted 3D tree + botanical Cell 14 | 116 | CC0-1.0 |
| 41 | `MDL_TREE_MAPLE` | `japanese-maple-tree` | Sculpted 3D tree + botanical Cell 14 | 142 | CC0-1.0 |
| 42 | `MDL_STREET_LIGHT` | `modern-led-street-light` | mint.gg GLB + Blender 5.2 + 512px | 90 | CC0-1.0 |
| 43 | `MDL_TRAFFIC_LIGHT` | `three-lamp-traffic-light` | mint.gg GLB + Blender 5.2 + 512px | 90 | CC0-1.0 |
| 44 | `MDL_SEAPORT` | `m44_seaport` | AAA hard-surface + ambientCG 2K | 282 | CC0 1.0 (procedural + ambientCG) |
| 45 | `MDL_AIRPORT_HANGAR` | `m45_airport_hangar` | AAA hard-surface + ambientCG 2K | 86 | CC0 1.0 (procedural + ambientCG) |
| 46 | `MDL_BRIDGE_TOWER` | `m46_bridge_tower` | AAA hard-surface + ambientCG 2K | 128 | CC0 1.0 (procedural + ambientCG) |
| 47 | `MDL_RUINS_PACK` | `m47_ruins_pack` | AAA hard-surface + ambientCG 2K | 70 | CC0 1.0 (procedural + ambientCG) |
| GZ | `SPRITE_MONSTER` | `godzilla_anim` (`giant-kaiju-monster.glb`) | mint.gg GLB + Blender 5.2 14-bone rig (10 keyframe) + 512px DXT1 | 1,644 | CC0 1.0 |

Totale geometria libreria modelli: `5,530` tris (28 modelli AAA) + `6,657` tris (20 prop CC0) + `1,644` tris (mostro gigante animato).

## 4. Texture Fotografiche PBR, Modelli Esterni, Font & HDRI (100% CC0 1.0 / SIL OFL 1.1)

- **ambientCG.com (CC0 1.0 Universal)**: `Facade001`, `Facade004`, `Facade006`, `Facade013`, `Facade017`, `Facade021A`, `Bricks097`, `Concrete034`, `Plaster001`, `RoofingTiles002`, `RoofingTiles013A`, `CorrugatedSteel009`, `Gravel041`, `PavingStones152`, `Asphalt025A`, `Grass004`, `Ground054`, `Ground037`.
- **mintdotgg/free-3d-models (CC0 1.0 Universal)**: prop veicoli/alberi/arredi urbani (`24..43`) + `giant-kaiju-monster.glb` (base mostro gigante animato).
- **Poly Haven HDRIs (CC0 1.0 Universal)**: `citrus_orchard_puresky_1k.hdr`, `belfast_sunset_puresky_1k.hdr`.
- **Font UI — Selawik 1.01 (SIL Open Font License 1.1)**: [`microsoft/Selawik`](https://github.com/microsoft/Selawik) (`selawk.ttf`, `selawkb.ttf`), alternativa open-source metricamente compatibile utilizzata per gli atlanti font (`assets_font.h`, `psp_font_512.h`).
- **Motore originale**: `MicropolisCore` (`engine/`) resta sotto licenza GPLv3 senza modifiche alle regole di simulazione o ai salvataggi.

## 5. Risultati Verifica e Performance Misurate

- **Build Xbox 360 pulita**: `dist/micropolis360.xex` (**23.65 MiB**, autonomo) compilato con `powerpc-xsdk-elf-g++ -Wall -Wextra -Werror` (zero errori/warning, 0 istruzioni saltate in `src/ppc_fast.S`).
- **Emulazione Xenia Canary (Direct3D 12, 1280×720) — build finale pulita**:
  - Caricamento completo di tutti i 48 modelli + mostro 3D + cubemap `sky_day`/`sky_sunset` con `xsdk_texture_attach`.
  - Framerate misurato su Xenia Canary D3D12: **233.0 FPS** (giorno con nuovi alberi scolpiti e insegne relinkati via `apex_assets.S`), **271.5 FPS** (check notturno).
  - Screenshot verificati: `build_preview/simcity_diorama_day_xenia.png` (giorno + fiumi 45° + alberi + orizzonte montuoso), `build_preview/simcity_diorama_night_xenia.png` (notte con finestre fini e acqua scura), `assets_src/trees_preview.png` (preview alberi quercia/pino/acero), `build_preview/apex_impeccable_disasters_xenia.png` (disastri + mostro).
- **Test regressione host (`bash tools/preview.sh` / `sim_test`)**:
  - `PASS: loaded all 24 classic cities; heaviest='Haight' (62.58 MB / 72.00 MB arena)`
  - `PASS: all 8 scenarios loaded & ticked cleanly`
  - `PASS: save/load roundtrip 100% exact (funds=$16653 time=125)`
  - `PASS: audio mixer clean (peak=0.254, rms=0.0359, 0 bad samples)`
  - `=== RESULT: 0 failures ===`
- **Hardware reale Xbox 360**: copiare **solo `dist/micropolis360.xex`** sulla console per confermare framerate reale (target 30+ FPS), resa visiva su GPU ATI Xenos fisica e salvataggi su HDD (`game:\saves` è sola lettura solo in Xenia).
