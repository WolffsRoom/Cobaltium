/* Stage 35: one Thumb-2 function per 64-bit saturating NEON form that
 * libcobalt uses (VQADD/VQSUB .S64/.U64, D and Q registers), so the probe can
 * tell which forms the emulator's CPU core executes.
 * void f(const int64_t a[2], const int64_t b[2], int64_t out[2]) */
.syntax unified
.thumb
.fpu neon
.text
.macro QFN name, insn
.global \name
.type \name,%function
.thumb_func
.balign 4
\name:
 vld1.64 {d2-d3},[r0]
 vld1.64 {d4-d5},[r1]
 \insn
 vst1.64 {d16-d17},[r2]
 bx lr
.endm
.macro DFN name, insn
.global \name
.type \name,%function
.thumb_func
.balign 4
\name:
 vld1.64 {d2},[r0]
 vld1.64 {d4},[r1]
 \insn
 vst1.64 {d16},[r2]
 bx lr
.endm
QFN vb_neon_vqsub_s64_q, "vqsub.s64 q8,q1,q2"
QFN vb_neon_vqadd_s64_q, "vqadd.s64 q8,q1,q2"
QFN vb_neon_vqsub_u64_q, "vqsub.u64 q8,q1,q2"
QFN vb_neon_vqadd_u64_q, "vqadd.u64 q8,q1,q2"
DFN vb_neon_vqsub_s64_d, "vqsub.s64 d16,d2,d4"
DFN vb_neon_vqadd_s64_d, "vqadd.s64 d16,d2,d4"
DFN vb_neon_vqsub_u64_d, "vqsub.u64 d16,d2,d4"
DFN vb_neon_vqadd_u64_d, "vqadd.u64 d16,d2,d4"
