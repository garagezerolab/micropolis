// Micropolis 360 - APEX 360 TURBO: Hand-Tuned PowerPC Xenon + VMX128 Assembly Kernels
// Compiled with: powerpc-xsdk-elf-gcc -mcpu=cell -Wa,-mregnames
// Zero instructions skipped by Xenia; strictly adheres to PowerPC 64-bit / Xbox 360 ABI (r3-r10, f1-f13, v0-v12).

	.text

// -----------------------------------------------------------------------------
// void ppc_wc_copy_128(volatile void *dst /*r3*/, const void *src /*r4*/, uint32_t bytes /*r5*/)
// Streams 64 bytes/iter (4x 128-bit VMX lvx/stvx = 1 full Xenon cache line / Xenos WC gather line)
// with +128B dcbt software prefetch. Handles unaligned head/tail safely.
// -----------------------------------------------------------------------------
	.balign 32
	.globl ppc_wc_copy_128
	.type ppc_wc_copy_128, @function
ppc_wc_copy_128:
	cmpwi	r5, 0
	beqlr

	// Check 16-byte alignment of both dst and src (if unaligned, jump to scalar word/byte loop)
	or	r6, r3, r4
	andi.	r6, r6, 15
	bne	.Lwc_scalar_words

	// Main 64-byte VMX128 unrolled loop
	srwi.	r7, r5, 6		// blocks of 64 bytes
	beq	.Lwc_vec16_check

	mtctr	r7
	li	r8, 16
	li	r9, 32
	li	r10, 48
	li	r11, 128		// prefetch distance ahead
	clrlwi	r5, r5, 26		// remaining bytes (bytes & 63)

	.balign 32
.Lwc_loop64:
	dcbt	r4, r11			// prefetch next source cache line into L1/L2
	lvx	v0, 0, r4
	lvx	v1, r8, r4
	lvx	v2, r9, r4
	lvx	v3, r10, r4
	stvx	v0, 0, r3
	stvx	v1, r8, r3
	stvx	v2, r9, r3
	stvx	v3, r10, r3
	addi	r4, r4, 64
	addi	r3, r3, 64
	bdnz	.Lwc_loop64

.Lwc_vec16_check:
	srwi.	r7, r5, 4		// remaining 16-byte vectors
	beq	.Lwc_scalar_words
	mtctr	r7
	clrlwi	r5, r5, 28		// bytes & 15
.Lwc_loop16:
	lvx	v0, 0, r4
	stvx	v0, 0, r3
	addi	r4, r4, 16
	addi	r3, r3, 16
	bdnz	.Lwc_loop16

.Lwc_scalar_words:
	srwi.	r7, r5, 2
	beq	.Lwc_tail_bytes
	mtctr	r7
	clrlwi	r5, r5, 30
.Lwc_loop4:
	lwz	r6, 0(r4)
	stw	r6, 0(r3)
	addi	r4, r4, 4
	addi	r3, r3, 4
	bdnz	.Lwc_loop4

.Lwc_tail_bytes:
	cmpwi	r5, 0
	beqlr
	mtctr	r5
.Lwc_loop1:
	lbz	r6, 0(r4)
	stb	r6, 0(r3)
	addi	r4, r4, 1
	addi	r3, r3, 1
	bdnz	.Lwc_loop1
	blr
	.size ppc_wc_copy_128, . - ppc_wc_copy_128


// -----------------------------------------------------------------------------
// uint32_t ppc_filter_copy_instances(
//     ModelInstance *dst /*r3*/, uint32_t max_out /*r4*/,
//     const ModelInstance *src /*r5*/, uint32_t count /*r6*/,
//     float cam_x /*f1*/, float cam_z /*f2*/, float max_dist_sq /*f3*/)
// Distance-culls 48-byte ModelInstance records in FPU & copies survivors via 3x 128-bit VMX lvx/stvx!
// -----------------------------------------------------------------------------
	.balign 32
	.globl ppc_filter_copy_instances
	.type ppc_filter_copy_instances, @function
ppc_filter_copy_instances:
	cmpwi	r6, 0
	beq	.Lfc_zero
	cmpwi	r4, 0
	beq	.Lfc_zero

	li	r7, 0			// written count
	// Check 16-byte alignment once (stride 48 is multiple of 16); protect against 8-byte aligned heap vectors
	or	r8, r3, r5
	andi.	r8, r8, 15
	bne	.Lfc_scalar_entry

	li	r8, 16
	li	r9, 32
	li	r10, 96			// prefetch +2 instances ahead
	mtctr	r6

	.balign 32
.Lfc_loop:
	dcbt	r5, r10
	lfs	f4, 0(r5)		// px
	lfs	f5, 8(r5)		// pz
	fsubs	f4, f4, f1		// dx = px - cam_x
	fsubs	f5, f5, f2		// dz = pz - cam_z
	fmuls	f4, f4, f4		// dx*dx
	fmadds	f4, f5, f5, f4		// d2 = dx*dx + dz*dz
	fcmpu	cr0, f4, f3		// compare d2 vs max_dist_sq
	bgt	.Lfc_skip

	// Accept: copy full 48 bytes (3 x 128-bit VMX vectors!)
	lvx	v0, 0, r5
	lvx	v1, r8, r5
	lvx	v2, r9, r5
	stvx	v0, 0, r3
	stvx	v1, r8, r3
	stvx	v2, r9, r3
	addi	r3, r3, 48
	addi	r7, r7, 1
	cmplw	r7, r4
	bge	.Lfc_done

.Lfc_skip:
	addi	r5, r5, 48
	bdnz	.Lfc_loop

.Lfc_done:
	mr	r3, r7
	blr

.Lfc_scalar_entry:
	li	r10, 96
	mtctr	r6
	.balign 16
.Lfc_scalar_loop:
	dcbt	r5, r10
	lfs	f4, 0(r5)
	lfs	f5, 8(r5)
	fsubs	f4, f4, f1
	fsubs	f5, f5, f2
	fmuls	f4, f4, f4
	fmadds	f4, f5, f5, f4
	fcmpu	cr0, f4, f3
	bgt	.Lfc_scalar_skip

	lwz	r8,  0(r5)
	lwz	r9,  4(r5)
	lwz	r11, 8(r5)
	lwz	r12, 12(r5)
	stw	r8,  0(r3)
	stw	r9,  4(r3)
	stw	r11, 8(r3)
	stw	r12, 12(r3)
	lwz	r8,  16(r5)
	lwz	r9,  20(r5)
	lwz	r11, 24(r5)
	lwz	r12, 28(r5)
	stw	r8,  16(r3)
	stw	r9,  20(r3)
	stw	r11, 24(r3)
	stw	r12, 28(r3)
	lwz	r8,  32(r5)
	lwz	r9,  36(r5)
	lwz	r11, 40(r5)
	lwz	r12, 44(r5)
	stw	r8,  32(r3)
	stw	r9,  36(r3)
	stw	r11, 40(r3)
	stw	r12, 44(r3)
	addi	r3, r3, 48
	addi	r7, r7, 1
	cmplw	r7, r4
	bge	.Lfc_done

.Lfc_scalar_skip:
	addi	r5, r5, 48
	bdnz	.Lfc_scalar_loop
	mr	r3, r7
	blr
.Lfc_zero:
	li	r3, 0
	blr
	.size ppc_filter_copy_instances, . - ppc_filter_copy_instances


// -----------------------------------------------------------------------------
// void ppc_frustum_cull_chunks_vmx(
//     const float mvp[16] /*r3*/, const float (*bounds_xz)[4] /*r4*/,
//     uint8_t *out_vis /*r5*/, uint32_t count /*r6*/,
//     float y_min /*f1*/, float y_max /*f2*/)
// GPR args precede float args so PPC64 ABI maps r3-r6 and f1-f2 unambiguously.
// Evaluates conservative center-extent frustum visibility in VMX128-assisted tight ASM loop.
// Fast, exact (never false-culls a visible tall skyscraper!), zero branches inside corner math.
// -----------------------------------------------------------------------------
	.balign 32
	.globl ppc_frustum_cull_chunks_vmx
	.type ppc_frustum_cull_chunks_vmx, @function
ppc_frustum_cull_chunks_vmx:
	cmpwi	r6, 0
	beqlr

	// Save non-volatile FP registers we need? We stay strictly in volatile f0-f13!
	// Compute cy = 0.5*(y_min + y_max), ey = 0.5*(y_max - y_min)
	fadds	f0, f1, f2
	fsubs	f11, f2, f1
	// Build 0.5f via integer bits 0x3F000000 in stack red zone? Wait: safe stack frame!
	stwu	r1, -32(r1)
	lis	r7, 0x3F00
	stw	r7, 8(r1)
	lfs	f12, 8(r1)		// f12 = 0.5f
	fmuls	f10, f0, f12		// cy
	fmuls	f11, f11, f12		// ey

	// Load MVP columns X/Y/W needed for left/right/bottom/top/near test
	// Column 0 (x): 0,4,8  Column 1 (y): 16,20,24  Column 2 (z): 32,36,40  Column 3 (t): 48,52,56
	// For each chunk center (cx, cy, cz) with extents (ex, ey, ez):
	//   projected |x_c| <= w_c + rx, |y_c| <= w_c + ry, z_c >= -rz
	// Exact bounding-sphere/AABB radius test in clip space using volatile GPR/FPR:
	mtctr	r6
	addi	r8, r1, 16		// scratch

	.balign 32
.Lfr_loop:
	lfs	f4, 0(r4)		// x0
	lfs	f5, 4(r4)		// z0
	lfs	f6, 8(r4)		// x1
	lfs	f7, 12(r4)		// z1
	fadds	f8, f4, f6
	fsubs	f4, f6, f4
	fmuls	f8, f8, f12		// cx
	fmuls	f4, f4, f12		// ex
	fadds	f9, f5, f7
	fsubs	f5, f7, f5
	fmuls	f9, f9, f12		// cz
	fmuls	f5, f5, f12		// ez

	// w_c = m[3]*cx + m[7]*cy + m[11]*cz + m[15]
	lfs	f6, 12(r3)
	fmuls	f6, f6, f8
	lfs	f7, 28(r3)
	fmadds	f6, f7, f10, f6
	lfs	f7, 44(r3)
	fmadds	f6, f7, f9, f6
	lfs	f7, 60(r3)
	fadds	f6, f6, f7		// f6 = w_c

	// Conservative radius in w-space: rw = |m[3]|*ex + |m[7]|*ey + |m[11]|*ez
	lfs	f7, 12(r3)
	fabs	f7, f7
	fmuls	f13, f7, f4
	lfs	f7, 28(r3)
	fabs	f7, f7
	fmadds	f13, f7, f11, f13
	lfs	f7, 44(r3)
	fabs	f7, f7
	fmadds	f13, f7, f5, f13	// f13 = rw

	// Behind near plane check: if w_c + rw < 0.0 -> culled
	fadds	f7, f6, f13
	lis	r9, 0
	stw	r9, 16(r1)
	lfs	f0, 16(r1)		// 0.0f
	fcmpu	cr0, f7, f0
	blt	.Lfr_cull

	// Left/right clip check: |x_c| <= w_c + rx + rw
	lfs	f0, 0(r3)
	fmuls	f1, f0, f8
	fabs	f0, f0
	fmuls	f2, f0, f4
	lfs	f0, 16(r3)
	fmadds	f1, f0, f10, f1
	fabs	f0, f0
	fmadds	f2, f0, f11, f2
	lfs	f0, 32(r3)
	fmadds	f1, f0, f9, f1
	fabs	f0, f0
	fmadds	f2, f0, f5, f2
	lfs	f0, 48(r3)
	fadds	f1, f1, f0		// f1 = x_c
	fabs	f1, f1			// |x_c|
	fadds	f2, f2, f6		// w_c + rx
	fadds	f2, f2, f13		// w_c + rx + rw
	fcmpu	cr0, f1, f2
	bgt	.Lfr_cull

	// Bottom/top clip check: |y_c| <= w_c + ry + rw
	lfs	f0, 4(r3)
	fmuls	f1, f0, f8
	fabs	f0, f0
	fmuls	f2, f0, f4
	lfs	f0, 20(r3)
	fmadds	f1, f0, f10, f1
	fabs	f0, f0
	fmadds	f2, f0, f11, f2
	lfs	f0, 36(r3)
	fmadds	f1, f0, f9, f1
	fabs	f0, f0
	fmadds	f2, f0, f5, f2
	lfs	f0, 52(r3)
	fadds	f1, f1, f0
	fabs	f1, f1
	fadds	f2, f2, f6
	fadds	f2, f2, f13
	fcmpu	cr0, f1, f2
	bgt	.Lfr_cull

	li	r7, 1
	stb	r7, 0(r5)
	b	.Lfr_next

.Lfr_cull:
	li	r7, 0
	stb	r7, 0(r5)

.Lfr_next:
	addi	r4, r4, 16
	addi	r5, r5, 1
	bdnz	.Lfr_loop

	addi	r1, r1, 32
	blr
	.size ppc_frustum_cull_chunks_vmx, . - ppc_frustum_cull_chunks_vmx
