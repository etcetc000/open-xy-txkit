/* txkit_native_prefetch on the device; native/prefetch.hpp holds the C reference
 * that defines it, prefetch_reference (nothing: a prefetch changes no value).
 *
 * void txkit_native_prefetch(const void* p, unsigned bytes), bytes 1..65535:
 * PREFETCH each 32-byte cache line of [p, p + bytes), so that the line fills
 * start before the code that reads the lines runs.
 * A leaf: no stack. Clobbers R0..R2, P0, P1, LC0/LT0/LB0, ASTAT.
 */
.section .text
.align 4
.global _txkit_native_prefetch
.type _txkit_native_prefetch, STT_FUNC
_txkit_native_prefetch:
    R1 = R0 + R1;
    R2 = -32;
    R0 = R0 & R2;
    R1 = R1 - R0;
    R1 += 31;
    R1 >>= 5;
    P0 = R0;
    P1 = R1;
    LSETUP (.Lline, .Lline) LC0 = P1;
.Lline:
    PREFETCH [P0++];
    RTS;
.size _txkit_native_prefetch, .-_txkit_native_prefetch
