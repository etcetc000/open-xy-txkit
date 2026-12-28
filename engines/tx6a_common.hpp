#pragma once
// Shared code for TX6 BD, SD and CP: ports of the Simple606-inspired MDS
// packages (MIT, Matthew Fecher / Fadedlimes; the notices are in
// THIRD-PARTY-NOTICES.md).
//
// DSP56300 arithmetic in 32 bits. Words are 24-bit (Q23) in i32.
// - `mpy x,y` then `move a1`: floor(x*y / 2^23)                    mpy1
// - floor(c*y / 2^22) (an `mpy` followed by `asl`), with the
//   coefficient pre-shifted C = c << 8                           fl22
// - `mpyr`: convergent rounding, exact (the tie is found from the low
//   32 bits of the integer product)                               mpyr
// - The noise generators are the packages' 24-bit LCGs, bit for bit. Their
//   state survives retriggers as on the MD (INIT seeds it once per voice,
//   TRIG does not); a magic word marks a voice whose INIT has run.
#include "../dsp.hpp"

namespace txkit { namespace tx6a {

using opxy::q31::multiply;

inline i32 mpy1(i32 x, i32 y) { return multiply(x, y * 256); }
inline i32 fl22(i32 c8, i32 y) { return multiply(c8, y * 2); }

// a1 of `mpyr x,y`: round(x*y / 2^23), ties to even.
inline i32 mpyr(i32 x, i32 y) {
    i32 r = (multiply(x * 256, y * 2) + 1) >> 1;
    if (((u32(x) * u32(y)) & 0x7fffffu) == 0x400000u) r &= ~1;
    return r;
}

// a1 of `asl a` + `rnd a` after `mpy c,y`: round(c*y / 2^22), c8 = c << 8.
// Ties round up here: that matches the reference renders (a ties-to-even
// check made BD's HEAT cases diverge by one LSB more often, not less).
inline i32 rnd22(i32 c8, i32 y) { return (multiply(c8, y * 4) + 1) >> 1; }

// a1 of `mpy x,x` `asr` `neg` `add #>$7fffff`: 1 - x^2/2 in Q23, with the
// neg of the exact product (a0 nonzero takes one more off).
inline i32 cos_coef(i32 x) {
    const i32 n = mpy1(x, x) >> 1;
    return 0x7fffff - n - ((u32(x) * u32(x) & 0xffffffu) != 0);
}

// 32 steps of x' = a x + c (mod 2^24) as one affine map, at compile time.
struct Affine { u32 a, c; };
constexpr Affine compose(Affine f, Affine g) {   // g after f
    return Affine{(g.a * f.a) & 0xffffffu, (g.a * f.c + g.c) & 0xffffffu};
}
constexpr Affine power(Affine f, unsigned n) { return n == 1 ? f : compose(f, power(f, n - 1)); }
inline u32 apply(Affine f, u32 x) { return (f.a * x + f.c) & 0xffffffu; }

// The SD/CP noise generator: x' = x * $fd43fd + $c39ec3 (mod 2^24).
inline u32 lcg_sd(u32 x) { return (x * 0xfd43fdu + 0xc39ec3u) & 0xffffffu; }

// The SD/CP band-pass (transposed direct form II, coefficients halved):
// w = b0 x; y = w + z1; z1 = a1 y + z2; z2 = a2 y - w.
struct Bandpass {
    i32 b0, a1, a2;   // << 8
    i32 z1, z2;
    void set(i32 cb0, i32 ca1, i32 ca2) { b0 = cb0 << 8; a1 = ca1 << 8; a2 = ca2 << 8; z1 = 0; z2 = 0; }
    i32 step(i32 x) {
        const i32 w = fl22(b0, x);
        const i32 y = w + z1;
        z1 = fl22(a1, y) + z2;
        z2 = fl22(a2, y) - w;
        return y;
    }
};

// Block passes for SD and CP, each a function the compiler does not inline:
// alone, a pass keeps its loop state in registers and gets a zero-overhead
// hardware loop.
//
// 32 steps of the SD/CP noise generator: y[i] = 2 (s24(x) >> SHIFT), ready for
// fl22. The LCG runs in the top 24 bits of r (the same sequence, no mask).
template <int SHIFT>
__attribute__((noinline)) inline void lcg_sd_block(u32& rng, i32* y) {
    u32 r = rng << 8;
    for (unsigned i = 0; i < 32; ++i) {
        r = r * 0xfd43fdu + (0xc39ec3u << 8);
        y[i] = (i32(r) >> (8 + SHIFT)) * 2;
    }
    rng = r >> 8;
}
// The band-pass over y[] (each 2x, from lcg_sd_block), in place.
__attribute__((noinline)) inline void bandpass_block(Bandpass& f, i32* y) {
    i32 z1 = f.z1, z2 = f.z2;
    const i32 b0 = f.b0, a1 = f.a1, a2 = f.a2;
    for (unsigned i = 0; i < 32; ++i) {
        const i32 w = multiply(b0, y[i]);
        const i32 v = w + z1;
        const i32 v2 = v * 2;
        z1 = multiply(a1, v2) + z2;
        z2 = multiply(a2, v2) - w;
        y[i] = v;
    }
    f.z1 = z1;
    f.z2 = z2;
}

}}
