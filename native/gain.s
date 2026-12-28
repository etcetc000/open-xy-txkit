/* txkit_native_gain on the device; native/gain.hpp holds the C reference that
 * defines it, gain_reference.
 *
 * void txkit_native_gain(i32* samples, unsigned count, i32 gain), count even,
 * 6..131070, gain 0..2^23 - 1: each x becomes x * (gain >> 8) (R *= R, 32
 * bits) plus x * ((gain & 255) << 23) as a truncating Q31 multiply (T), the
 * sum wrapping. Two samples a pass, three bundles each: a sample's multiply
 * (T) carries the store of the one before and the load of the one after (P0
 * reads, I0 writes); the first and last pairs are outside the loop so
 * nothing reads past the end.
 * Saves R4-R5 (8 bytes of stack). Clobbers R0..R3, P0..P2, I0, LC0/LT0/LB0,
 * ASTAT.
 */
.section .text
.align 4
.global _txkit_native_gain
.type _txkit_native_gain, STT_FUNC
_txkit_native_gain:
    [--SP] = R4;
    [--SP] = R5;
    R1 >>= 1;
    R1 += -2;                         /* pairs between the first and the last */
    P2 = R1;
    P0 = R0;                          /* read */
    I0 = R0;                          /* write */
    R4 = R2 >>> 8;                    /* high */
    R3 = 255;
    R3 = R2 & R3;
    R3 <<= 23;                        /* low */
    R2 = [P0++];
    R1 = R2 * R3 (T) || R5 = [P0++] || NOP;
    R2 *= R4;
    R0 = R2 + R1;
    R1 = R5 * R3 (T) || [I0++] = R0 || R2 = [P0++];
    R5 *= R4;
    R0 = R5 + R1;
    LSETUP (.Lstart, .Lend) LC0 = P2;
.Lstart:
    R1 = R2 * R3 (T) || [I0++] = R0 || R5 = [P0++];
    R2 *= R4;
    R0 = R2 + R1;
    R1 = R5 * R3 (T) || [I0++] = R0 || R2 = [P0++];
    R5 *= R4;
.Lend:
    R0 = R5 + R1;
    R1 = R2 * R3 (T) || [I0++] = R0 || R5 = [P0++];
    R2 *= R4;
    R0 = R2 + R1;
    R1 = R5 * R3 (T) || [I0++] = R0 || NOP;
    R5 *= R4;
    R0 = R5 + R1;
    [I0++] = R0;
    R5 = [SP++];
    R4 = [SP++];
    RTS;
.size _txkit_native_gain, .-_txkit_native_gain
