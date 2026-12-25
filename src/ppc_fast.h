#pragma once
#include <stdint.h>

struct ModelInstance;

// Hand-tuned PowerPC Xenon + VMX128 assembly kernels on Xbox 360 (portable C++ fallbacks on host).
extern "C" {
// Fast Write-Combined GPU memory copy using dcbt prefetch + 4x unrolled 128-bit VMX128 lvx/stvx (64B/iter).
void ppc_wc_copy_128(volatile void *dst, const void *src, uint32_t bytes);

// Fast 80-chunk AABB frustum cull using VMX128-assisted tight ASM loop.
// bounds_xz[i] = { x0, z0, x1, z1 }. Writes 1 to out_vis[i] if visible, 0 if culled.
// Integer/pointer args precede float args so GPRs stay strictly in r3-r6 and floats in f1-f2 on PPC64 ABI.
void ppc_frustum_cull_chunks_vmx(const float mvp[16], const float (*bounds_xz)[4],
                                 uint8_t *out_vis, uint32_t count,
                                 float y_min, float y_max);

// Tight FPU distance-squared filter + 3x 128-bit VMX128 lvx/stvx copy (48B exact ModelInstance).
// Returns number of instances written into dst.
uint32_t ppc_filter_copy_instances(ModelInstance *dst, uint32_t max_out,
                                   const ModelInstance *src, uint32_t count,
                                   float cam_x, float cam_z, float max_dist_sq);
}
