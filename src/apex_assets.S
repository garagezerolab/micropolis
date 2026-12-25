// Micropolis 360 - APEX 360 TURBO: Self-contained embedded PBR assets & 44 CC0 models (.rodata)
// Eliminates external game:/assets/ file dependencies & missing-asset black screens on real Xbox 360!

.section .rodata

.macro EMBED_ASSET sym, path
    .balign 64
    .globl \sym\()_start
    .globl \sym\()_end
\sym\()_start:
    .incbin "\path"
\sym\()_end:
.endm

EMBED_ASSET apex_world_alb,    "generated/world_albedo_dxt5.bin"
EMBED_ASSET apex_world_nrm,    "generated/world_normal_dxn.bin"
EMBED_ASSET apex_world_orm,    "generated/world_orm_dxt1.bin"
EMBED_ASSET apex_macro_var,    "generated/macro_var_dxt1.bin"
EMBED_ASSET apex_sky_day,      "generated/sky_day_cube.bin"
EMBED_ASSET apex_sky_sunset,   "generated/sky_sunset_cube.bin"
EMBED_ASSET apex_models_mesh,  "generated/models_mesh.bin"
EMBED_ASSET apex_models_alb,   "generated/models_albedo_dxt1.bin"
EMBED_ASSET apex_models_orm,   "generated/models_orm_dxt1.bin"
EMBED_ASSET apex_arch_alb,      "generated/arch_albedo_dxt5.bin"
EMBED_ASSET apex_arch_nrm,      "generated/arch_normal_dxn.bin"
EMBED_ASSET apex_arch_orm,      "generated/arch_orm_dxt1.bin"
EMBED_ASSET apex_godzilla_anim, "generated/godzilla_anim.bin"
EMBED_ASSET apex_godzilla_alb,  "generated/godzilla_alb_dxt1.bin"
