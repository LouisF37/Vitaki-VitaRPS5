// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// OpenSSL's NEON code for GHASH and AES (third-party/openssl-arm) under names of our own, and two entry
// points to its bit-sliced AES. OpenSSL only offers it as a counter mode whose counter is
// big-endian, while Remote Play's counter is little-endian: we need the plain block cipher.
//
// Assembles to nothing without NEON, so the file can be part of every build.

#if defined(__arm__) && defined(__ARM_NEON__) && defined(__ARMEL__)

#define gcm_init_neon chiaki_neon_gcm_init
#define gcm_gmult_neon chiaki_neon_gcm_gmult
#define gcm_ghash_neon chiaki_neon_gcm_ghash

#include "../../third-party/openssl-arm/ghash-armv4.S"
#include "../../third-party/openssl-arm/bsaes-armv7.S"

// void chiaki_neon_bsaes_key(uint8_t sliced[1184], const uint32_t round_keys[44])
// AES-128 only: ten rounds.
.globl	chiaki_neon_bsaes_key
.type	chiaki_neon_bsaes_key,%function
.align	4
chiaki_neon_bsaes_key:
	stmdb	sp!, {r4,r5,r6,lr}
	vstmdb	sp!, {d8-d15}
	mov	r12, r0
	mov	r4, r1
	mov	r5, #10
	bl	_bsaes_key_convert
	veor	q7, q7, q15		@ fix up last round key
	vstmia	r12, {q7}
	vldmia	sp!, {d8-d15}
	ldmia	sp!, {r4,r5,r6,pc}
.size	chiaki_neon_bsaes_key,.-chiaki_neon_bsaes_key

// void chiaki_neon_bsaes_encrypt(uint8_t *blocks, size_t groups, const uint8_t sliced[1184])
// Encrypts groups * 8 blocks of 16 bytes in place; groups > 0.
.globl	chiaki_neon_bsaes_encrypt
.type	chiaki_neon_bsaes_encrypt,%function
.align	4
chiaki_neon_bsaes_encrypt:
	stmdb	sp!, {r4,r5,r6,r7,r8,lr}
	vstmdb	sp!, {d8-d15}
	mov	r7, r1
	mov	r8, r2
.Lchiaki_bsaes_group:
	vld1.8	{q0,q1}, [r0]!
	vld1.8	{q2,q3}, [r0]!
	vld1.8	{q4,q5}, [r0]!
	vld1.8	{q6,q7}, [r0]
	sub	r0, r0, #96
	mov	r4, r8
	mov	r5, #10
	bl	_bsaes_encrypt8
	vst1.8	{q0,q1}, [r0]!
	vst1.8	{q4}, [r0]!
	vst1.8	{q6}, [r0]!
	vst1.8	{q3}, [r0]!
	vst1.8	{q7}, [r0]!
	vst1.8	{q2}, [r0]!
	vst1.8	{q5}, [r0]!
	subs	r7, r7, #1
	bne	.Lchiaki_bsaes_group
	vldmia	sp!, {d8-d15}
	ldmia	sp!, {r4,r5,r6,r7,r8,pc}
.size	chiaki_neon_bsaes_encrypt,.-chiaki_neon_bsaes_encrypt

#endif

#if defined(__linux__) && defined(__ELF__)
.section	.note.GNU-stack,"",%progbits
#endif
