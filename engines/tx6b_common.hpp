#pragma once
// Shared code for the TX6 toms (LT, HT) and metals (CH, OH, CY): ports of the
// Simple606-inspired MDS packages (MIT, Matthew Fecher / Fadedlimes; notices in
// THIRD-PARTY-NOTICES.md). Each engine header supplies
// its package tables and constants; the voice structure lives here.
//
// The ports reproduce the DSP56300 programs sample for sample:
// - Signals are 24-bit words (Q23) in i32; block-rate `mpyr` uses the exact
//   48-bit product with convergent rounding.
// - A sum of two products that the 56k truncates once in its accumulator is
//   two floored native multiplies (off by at most one) corrected by the low
//   bits of the exact sum, which wrapping 32-bit multiplies give directly.
// - floor(c v / 2^22) is one native multiply of c << 8 by v << 1.
// - The sample loops run as passes over the block (noise band, each
//   oscillator, the mix), each with few enough live values to stay in
//   registers on the Blackfin.
// - The noise is the package's 24-bit LCG, bit for bit. Its state survives
//   retriggers as on the MD (INIT seeds a voice once; TRIG does not).
#include "../dsp.hpp"

namespace txkit { namespace tx6b {

using opxy::q31::multiply;

// Exact signed 24x24 product as hi * 2^24 + lo, 0 <= lo < 2^24.
inline void mul48(i32 x, i32 y, i32& hi, i32& lo) {
    const i32 xh = x >> 12, xl = x & 0xfff, yh = y >> 12, yl = y & 0xfff;
    const i32 mid = xh * yl + xl * yh;                  // |mid| < 2^24
    const i32 low = xl * yl + ((mid & 0xfff) << 12);    // < 2^25
    hi = xh * yh + (mid >> 12) + (low >> 24);
    lo = low & 0xffffff;
}

// `mpyr x,y,a` then `move a1`: fractional product rounded convergently to 24
// bits. x, y are 24-bit: floor(x y / 2^16) from one native multiply (no
// saturation), the low 23 bits from the wrapped integer product.
inline i32 mpyr(i32 x, i32 y) {
    i32 a1 = multiply(x * 256, y * 128) >> 7;
    const u32 rem = (u32(x) * u32(y)) & 0x7fffffu;
    if (rem > 0x400000u || (rem == 0x400000u && (a1 & 1))) ++a1;
    return a1;
}

// The packages' noise: x' = x * $fd43fd + $c39ec3 (mod 2^24); sample = x / 2.
inline u32 lcg(u32 x) { return (x * 0xfd43fdu + 0xc39ec3u) & 0xffffffu; }

inline i32 sat24q(i32 x) { return x > 0x7fffff ? 0x7fffff : x < -0x800000 ? -0x800000 : x; }

// A coefficient c for floor(c v / 2^22) (the loops' `mpy` + `asl` + `move a1`).
struct Coef {
    i32 q;     // c << 8 for the native multiply
    i32 raw;   // c, for exact low bits
    void set(i32 c) { q = c << 8; raw = c; }
};

// Band-pass biquad shared by every program, coefficients stored halved:
// y = b0 x + z1; z1 = a1 y + z2; z2 = a2 y - b0 x.
struct Biquad {
    Coef b0, a1, a2;
    i32 z1, z2;
    void set(i32 cb0, i32 ca1, i32 ca2) { b0.set(cb0); a1.set(ca1); a2.set(ca2); z1 = 0; z2 = 0; }
};

// The sample loops run as passes over the block, each a function the
// compiler does not inline: alone, a pass keeps its loop state in registers
// and gets a zero-overhead hardware loop, which the inlined loops lost.

// One block of band-passed noise into y[32]. The LCG runs in the top 24 bits
// of r (the same sequence, no mask); the sample is s24(x) / 2, floored.
__attribute__((noinline)) inline void noise_block(u32& rng, i32* y) {
    u32 r = rng << 8;
    for (unsigned i = 0; i < 32; ++i) {
        r = r * 0xfd43fdu + (0xc39ec3u << 8);
        y[i] = (i32(r) >> 9) * 2;
    }
    rng = r >> 8;
}
__attribute__((noinline)) inline void band_block(Biquad& f, i32* y) {
    i32 z1 = f.z1, z2 = f.z2;
    const i32 b0 = f.b0.q, a1 = f.a1.q, a2 = f.a2.q;
    for (unsigned i = 0; i < 32; ++i) {
        const i32 x = multiply(b0, y[i]);
        const i32 v = x + z1;
        const i32 v2 = v << 1;
        z1 = multiply(a1, v2) + z2;
        z2 = multiply(a2, v2) - x;
        y[i] = v;
    }
    f.z1 = z1;
    f.z2 = z2;
}

inline void noise_band(u32& rng, Biquad& f, i32* y) {
    noise_block(rng, y);
    band_block(f, y);
}

// y[i] limited to 24 bits.
__attribute__((noinline)) inline void limit_block(const i32* x, i32* y) {
    for (unsigned i = 0; i < 32; ++i) y[i] = sat24q(x[i]);
}

// ---------------------------------------------------------------------------
// Toms (TX6 LT, HT): two damped resonators plus enveloped band-pass noise.
// control_1[DEC/2] = remaining, fp, sp, r0, r1, d0, d1
// control_2[TUNE/2] = p0, cos0, p1, cos1, [qbase, glide,] b0, a1, a2
// layer[NOIS & ~1] = fast, slow
struct TomSpec {
    const i32* control_1;
    const i32* control_2;
    const i32* layer;
    unsigned c2_words;     // 9 with glide (LT), 7 without (HT)
    bool glide;
    i32 s0, s1;            // resonator starting values
    u32 seed;              // INIT's noise seed
    u32 magic;             // marks a voice whose INIT has run
};

struct TomState {
    u32 magic, rng;
    i32 remaining, fp, sp;
    i32 r0, qbase, glide;
    Biquad f;
    Coef c0, d0, c1, d1;
    i32 s0, p0, s1, p1;
    i32 fast, slow, amp;   // noise envelope
};

inline void tom_trigger(TomState& s, const u32* p, const TomSpec& k) {
    if (s.magic != k.magic) { s.magic = k.magic; s.rng = k.seed; }
    const i32* c1 = k.control_1 + 7 * ((p[1] * 128) >> 8 & 0x3f);
    const i32* c2 = k.control_2 + k.c2_words * ((p[0] * 128) >> 8 & 0x3f);
    s.remaining = c1[0];
    s.fp = c1[1];
    s.sp = c1[2];
    s.r0 = c1[3];
    s.c0.set(mpyr(c1[3], c2[1]));
    s.d0.set(c1[5]);
    s.c1.set(mpyr(c1[4], c2[3]));
    s.d1.set(c1[6]);
    s.p0 = c2[0];
    i32 p1 = c2[2];
    const i32* bq = c2 + 4;
    if (k.glide) { s.qbase = c2[4]; s.glide = c2[5]; bq += 2; }
    else { s.qbase = 0; s.glide = 0; }
    s.f.set(bq[0], bq[1], bq[2]);
    s.s0 = k.s0;
    i32 s1 = k.s1;
    const i32* layer = k.layer + (p[2] & 0x7e);
    s.fast = layer[0];
    s.slow = layer[1];
    s.amp = 0;
    const u32 over = p[3];
    if (over != 127) {
        const i32 g = i32(over << 16);
        s1 = mpyr(s1, g);
        p1 = mpyr(p1, g);
    }
    s.s1 = s1;
    s.p1 = p1;
}

// The resonators run on doubled values (s2 = 2 s, p2 = 2 p), so the native
// multiplies take them directly. The wrapped integer products of the same
// operands give c s2 - d p2 = 2 (c s - d p) shifted up by 8: the exact
// difference's low 23 bits, its bit 22 at bit 31.
//
// Resonator 0 truncates: floor((c s - d p) / 2^22). The two floors give that
// or one more; the exact difference's bit 22 decides. Each step leaves its
// doubled output in place of the previous value, so a loop pass of two
// samples swaps the two values' roles with no copies.
inline i32 res_floor(i32 cq, i32 dq, i32 s2, i32& p2) {
    const i32 t = multiply(cq, s2) - multiply(dq, p2);
    const u32 e = u32(cq) * u32(s2) - u32(dq) * u32(p2);
    const i32 f = t - i32(((u32(t) << 31) ^ e) >> 31);
    p2 = f * 2;
    return f;
}
// Resonator 1 rounds (`rnd`, convergent): F + 1 when the remainder r (the
// exact difference's low 22 bits) is over half, or half with F odd; F's
// parity is the difference's bit 22.
inline i32 res_round(i32 cq, i32 dq, i32 s2, i32& p2) {
    const i32 t = multiply(cq, s2) - multiply(dq, p2);
    const u32 e = u32(cq) * u32(s2) - u32(dq) * u32(p2);
    const u32 odd = e >> 31;
    const i32 f = t - i32((u32(t) ^ odd) & 1) + i32(((e << 1 >> 10) + odd + 0x1fffff) >> 22);
    p2 = f * 2;
    return f;
}
// Resonator 0, mixed with the enveloped noise y: floor(y amp / 2^23).
__attribute__((noinline)) inline void tom_res0(TomState& s, const i32* y, i32 amp, i32 step, i32* mix) {
    const i32 cq = s.c0.q, dq = s.d0.q;
    i32 s2 = s.s0 * 2, p2 = s.p0 * 2;
    u32 amp8 = u32(amp) << 8;
    const u32 step8 = u32(step) << 8;
    for (unsigned i = 0; i < 32; i += 2) {
        mix[i] = res_floor(cq, dq, s2, p2) + multiply(y[i], i32(amp8));
        amp8 += step8;
        mix[i + 1] = res_floor(cq, dq, p2, s2) + multiply(y[i + 1], i32(amp8));
        amp8 += step8;
    }
    s.s0 = s2 >> 1;
    s.p0 = p2 >> 1;
}
// Resonator 1, added to mix.
__attribute__((noinline)) inline void tom_res1(TomState& s, i32* mix) {
    const i32 cq = s.c1.q, dq = s.d1.q;
    i32 s2 = s.s1 * 2, p2 = s.p1 * 2;
    for (unsigned i = 0; i < 32; i += 2) {
        mix[i] += res_round(cq, dq, s2, p2);
        mix[i + 1] += res_round(cq, dq, p2, s2);
    }
    s.s1 = s2 >> 1;
    s.p1 = p2 >> 1;
}

inline void tom_render(TomState& s, i32* out, const TomSpec& k) {
    if (s.remaining == 0) {
        for (unsigned i = 0; i < 32; ++i) out[i] = 0;
        return;
    }
    --s.remaining;
    if (k.glide) {
        // c0 = r0 * (1 - q^2 / 2), q = qbase + glide; glide decays per block.
        const i32 q = s.qbase + s.glide;
        s.glide = mpyr(s.glide, 0x7e2da6);
        i32 hi, lo;
        mul48(q, q, hi, lo);
        s.c0.set(mpyr(0x7fffff - hi - (lo != 0), s.r0));
    }
    s.fast = mpyr(s.fast, s.fp);
    s.slow = mpyr(s.slow, s.sp);
    // Noise gain ramps from the last endpoint by floor((new - old) / 32) per sample.
    const i32 target = s.fast + s.slow;
    const i32 step = (target - s.amp) >> 5;
    i32 amp = s.amp;
    s.amp = target;

    noise_band(s.rng, s.f, out);
    i32 mix[32];
    tom_res0(s, out, amp, step, mix);
    tom_res1(s, mix);
    limit_block(mix, out);
}

inline bool tom_idle(const TomState& s) { return s.remaining == 0; }

// ---------------------------------------------------------------------------
// Metals (TX6 CH, OH, CY): band-pass noise plus two sine oscillators, gains
// interpolated per sample between block endpoints, with a final linear fade.
// control_1[DEC/2] = remaining, fp, sp, fade
// control_2[TUNE/2] = b0, a1, a2, s0, p0, c0, s1, p1, c1
struct MetalSpec {
    const i32* control_1;
    const i32* control_2;
    const i32* layer;      // CH/OH: metal_table[METL/2] = tone, noise, click; CY: bell[BELL/2]
    bool metal;            // CH/OH layout; else CY
    i32 fast, slow;        // envelope starts
    i32 bell, click;       // starting values (CH/OH take click from the table, CY bell)
    i32 bell_decay, click_decay;
    i32 tone, noise;       // CY's fixed layer gains
    u32 seed;
    u32 magic;
};

struct MetalState {
    u32 magic, rng;
    i32 remaining, fp, sp, fade;
    Biquad f;
    Coef c0, c1;
    i32 s0, p0, s1, p1;
    i32 fast, slow, attack, bell, click;
    i32 tone, noise;       // layer gains
    i32 tg, ng;            // block-end gains (interpolation start)
};

inline void metal_trigger(MetalState& s, const u32* p, const MetalSpec& k) {
    if (s.magic != k.magic) { s.magic = k.magic; s.rng = k.seed; }
    const i32* c1 = k.control_1 + 4 * ((p[1] * 128) >> 8 & 0x3f);
    const i32* c2 = k.control_2 + 9 * ((p[0] * 128) >> 8 & 0x3f);
    s.remaining = c1[0];
    s.fp = c1[1];
    s.sp = c1[2];
    s.fade = c1[3];
    s.f.set(c2[0], c2[1], c2[2]);
    s.s0 = c2[3];
    s.p0 = c2[4];
    s.c0.set(c2[5]);
    s.s1 = c2[6];
    s.p1 = c2[7];
    s.c1.set(c2[8]);
    s.fast = k.fast;
    s.slow = k.slow;
    s.attack = 0x7fffff;
    const unsigned v = (p[2] * 128) >> 8;
    if (k.metal) {
        const i32* m = k.layer + 3 * v;
        s.tone = m[0];
        s.noise = m[1];
        s.click = m[2];
        s.bell = k.bell;
    } else {
        s.tone = k.tone;
        s.noise = k.noise;
        s.click = k.click;
        s.bell = k.layer[v];
    }
    s.tg = 0;
    s.ng = 0;
}

// The two sine oscillators: s' = floor(c s / 2^22) - p (the first limited),
// two samples per loop pass, the new value replacing the previous one.
__attribute__((noinline)) inline void metal_sine0(MetalState& s, i32* tone) {
    const i32 c = s.c0.q;
    i32 s0 = s.s0, p0 = s.p0;
    for (unsigned i = 0; i < 32; i += 2) {
        tone[i] = p0 = sat24q(multiply(c, s0 * 2) - p0);
        tone[i + 1] = s0 = sat24q(multiply(c, p0 * 2) - s0);
    }
    s.s0 = s0;
    s.p0 = p0;
}
__attribute__((noinline)) inline void metal_sine1(MetalState& s, i32* tone) {
    const i32 c = s.c1.q;
    i32 s1 = s.s1, p1 = s.p1;
    for (unsigned i = 0; i < 32; i += 2) {
        tone[i] += p1 = multiply(c, s1 * 2) - p1;
        tone[i + 1] += s1 = multiply(c, p1 * 2) - s1;
    }
    s.s1 = s1;
    s.p1 = p1;
}
// y = floor((y ng + t tg) / 2^21), limited, the gains ramping by dn, dt: two
// floors give that or one less; the exact sum's bit 21 (bit 31 of the
// operands' wrapped product sum, as 4 y, 4 t, ng << 8, tg << 8) decides.
__attribute__((noinline)) inline void metal_mix(i32* y, const i32* tone, i32 ng, i32 dn, i32 tg, i32 dt) {
    u32 ng8 = u32(ng) << 8, tg8 = u32(tg) << 8;
    const u32 dn8 = u32(dn) << 8, dt8 = u32(dt) << 8;
    for (unsigned i = 0; i < 32; ++i) {
        const i32 y4 = y[i] * 4, t4 = tone[i] * 4;
        const i32 v = multiply(y4, i32(ng8)) + multiply(t4, i32(tg8));
        const u32 e = u32(y4) * ng8 + u32(t4) * tg8;
        y[i] = sat24q(v + i32(((u32(v) << 31) ^ e) >> 31));
        ng8 += dn8;
        tg8 += dt8;
    }
}

inline void metal_render(MetalState& s, i32* out, const MetalSpec& k) {
    if (s.remaining == 0) {
        for (unsigned i = 0; i < 32; ++i) out[i] = 0;
        return;
    }
    const i32 rem = --s.remaining;
    // Final fade: min(remaining * fade, 1) (`asl #23` of the product, then `tgt`).
    // floor(rem fade / 2^16) tells a product of 2^23 or more; below that the
    // wrapped integer product is exact.
    const i32 gain = multiply(rem * 256, s.fade * 128) >= 128 ? 0x7fffff : i32(u32(rem) * u32(s.fade) & 0xffffffu);
    s.fast = mpyr(s.fast, s.fp);
    s.slow = mpyr(s.slow, s.sp);
    s.attack = mpyr(s.attack, 0x1dfcd2);
    s.bell = mpyr(s.bell, k.bell_decay);
    s.click = mpyr(s.click, k.click_decay);
    const i32 env = mpyr(mul23(0x7fffff - s.attack, s.fast + s.slow), gain);
    const i32 tg_end = mpyr(mul23(s.bell + 0x400000, s.tone), env);
    const i32 ng_end = (mul23(env, s.noise) + s.click) >> 1;
    // Gains ramp from the last endpoints by floor((new - old) / 32) per sample.
    i32 tg = s.tg, ng = s.ng;
    const i32 dt = (tg_end - tg) >> 5, dn = (ng_end - ng) >> 5;
    s.tg = tg_end;
    s.ng = ng_end;

    noise_band(s.rng, s.f, out);
    i32 tone[32];
    metal_sine0(s, tone);
    metal_sine1(s, tone);
    metal_mix(out, tone, ng, dn, tg, dt);
}

inline bool metal_idle(const MetalState& s) { return s.remaining == 0; }

}}  // namespace txkit::tx6b
