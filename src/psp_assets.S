    .section .rodata

    .macro EMBED_PSP sym, path
    .balign 16
    .global \sym\()_start
    .global \sym\()_end
\sym\()_start:
    .incbin "\path"
\sym\()_end:
    .endm

    EMBED_PSP psp_world_alb,      "src/generated/psp/psp_world_alb.bin"
    EMBED_PSP psp_arch_alb,       "src/generated/psp/psp_arch_alb.bin"
    EMBED_PSP psp_arch_night_alb, "src/generated/psp/psp_arch_night_alb.bin"
    EMBED_PSP psp_prop_alb,       "src/generated/psp/psp_prop_alb.bin"
    EMBED_PSP psp_godzilla_alb,   "src/generated/psp/psp_godzilla_alb.bin"
    EMBED_PSP psp_models_mesh,    "src/generated/psp/psp_models_mesh.bin"
    EMBED_PSP psp_godzilla_anim,  "src/generated/psp/psp_godzilla_anim.bin"
