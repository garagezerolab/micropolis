    .section .rodata
    .balign 64
    .global photo_albedo_dxt5_start
    .global photo_albedo_dxt5_end
photo_albedo_dxt5_start:
    .incbin "generated/photo_albedo_dxt5.bin"
photo_albedo_dxt5_end:

    .balign 64
    .global photo_normal_dxn_start
    .global photo_normal_dxn_end
photo_normal_dxn_start:
    .incbin "generated/photo_normal_dxn.bin"
photo_normal_dxn_end:
