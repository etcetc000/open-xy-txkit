/* txkit_native_peak on the device; native/peak.hpp holds the C reference that
 * defines it, peak_reference.
 *
 * i32 txkit_native_peak(const i32* samples, unsigned count, i32* least),
 * count 1..65535: returns the largest |x| (ABS saturates -2^31 to 2^31 - 1)
 * and stores the smallest x, both from 0. Each pass keeps the largest and the
 * smallest x while loading the next; the largest |x| is then the larger of
 * the largest x and |the smallest|: max |x| = max(max x, -min x).
 * A leaf: no stack. Clobbers R0..R3, P0..P2, LC0/LT0/LB0, ASTAT.
 */
.section .text
.align 4
.global _txkit_native_peak
.type _txkit_native_peak, STT_FUNC
_txkit_native_peak:
    P0 = R0;
    P2 = R2;
    R1 += -1;
    P1 = R1;
    R0 = 0;
    R3 = 0;
    R2 = [P0++];
    CC = R1 == 0;
    IF CC JUMP .Llast;                /* LC0 = 0 would still run the body once */
    LSETUP (.Lstart, .Lend) LC0 = P1;
.Lstart:
    R0 = MAX (R0, R2);
.Lend:
    R3 = MIN (R3, R2) || R2 = [P0++] || NOP;
.Llast:
    R0 = MAX (R0, R2);
    R3 = MIN (R3, R2);
    R1 = ABS R3;
    R0 = MAX (R0, R1);
    [P2] = R3;
    RTS;
.size _txkit_native_peak, .-_txkit_native_peak
