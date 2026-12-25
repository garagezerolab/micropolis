    .section .rodata

    .macro EMBED_LNX sym, path
    .balign 16
    .global \sym\()_start
    .global \sym\()_end
\sym\()_start:
    .incbin "\path"
\sym\()_end:
    .endm

    EMBED_LNX lnx_world_alb,     "src/generated/world_albedo_dxt5.bin"
    EMBED_LNX lnx_arch_alb,      "src/generated/arch_albedo_dxt5.bin"
    EMBED_LNX lnx_models_alb,    "src/generated/models_albedo_dxt1.bin"
    EMBED_LNX lnx_godzilla_alb,  "src/generated/godzilla_alb_dxt1.bin"
    EMBED_LNX lnx_models_mesh,   "src/generated/models_mesh.bin"
    EMBED_LNX lnx_godzilla_anim, "src/generated/godzilla_anim.bin"
