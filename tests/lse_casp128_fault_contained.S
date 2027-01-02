// SPDX-License-Identifier: GPL-3.0-or-later
//
// Standalone AArch64 proof helper for fault-contained, genuinely atomic 128-bit CASP
// emulation. This is a test fixture, not wired into the iDroid kernel yet.
//
// int idroid_lse_casp128_fault_contained(
//     uint64_t* address, uint64_t expected[2],
//     uint64_t desired_lo, uint64_t desired_hi, uint32_t order);
//
// order bit 0 = acquire, bit 1 = release.
// Returns 1 on swap, 0 on mismatch (expected[] receives the observed pair),
// -1 when the guest memory access faults (expected[] remains unchanged).
//
// x0=address, x1=expected, x2=desired_lo, x3=desired_hi, w4=order
// x5/x6=compare pair, x7/x8=loaded pair, w9=STXP status.

.text
.p2align 2
.global idroid_lse_casp128_fault_contained
.type idroid_lse_casp128_fault_contained, %function
idroid_lse_casp128_fault_contained:
    ldp x5, x6, [x1]

    .global idroid_lse_fault_lo
idroid_lse_fault_lo:
1:
    tbz w4, #0, 2f
    ldaxp x7, x8, [x0]
    b 3f
2:
    ldxp x7, x8, [x0]
3:
    cmp x7, x5
    ccmp x8, x6, #0, eq
    b.ne 4f

    tbz w4, #1, 5f
    stlxp w9, x2, x3, [x0]
    b 6f
5:
    stxp w9, x2, x3, [x0]
6:
    cbnz w9, 1b
    mov w0, #1
    b 7f

4:
    clrex
    mov w0, #0

7:
    .global idroid_lse_fault_hi
idroid_lse_fault_hi:
    stp x7, x8, [x1]
    ret

    .global idroid_lse_fault_recover
idroid_lse_fault_recover:
    clrex
    mov w0, #-1
    ret
.size idroid_lse_casp128_fault_contained, .-idroid_lse_casp128_fault_contained

.section .note.GNU-stack,"",%progbits
