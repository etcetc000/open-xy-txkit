#pragma once
#include "waves.hpp"

// Fixed-point percussion building blocks. All arithmetic is per voice.
// Phase is a wrapping uint32 cycle at 44100 Hz. Audio stays in Q15 until
// the output shaper expands it to the kit's Q23 bus.
namespace txkit { namespace synth {

inline i32 wave(u32 phase) {
    const u32 i = phase >> 24;
    const i32 a = cycle[i];
    return a + ((cycle[i+1] - a) * i32((phase >> 12) & 4095) >> 12);
}
inline i32 frac(i32 x, i32 q15) { return opxy::q31::multiply(x, q15 * 65536); }
inline i32 shape(i32 x) {
    // Linear through half-scale, quadratic soft knee, bounded asymptote.
    const i32 a = x < 0 ? -x : x;
    if (a <= 16384) return x * 256;
    const i32 r = a < 49152 ? 49152 - a : 0;
    const i32 y = 8388607 - (r * r >> 8);
    return x < 0 ? -y : y;
}
struct Env {
    i32 level, rate;
    void set(u32 n) { rate = falls[n]; level = 0x7fffffff; }
    i32 scale(i32 x) const { return opxy::q31::multiply(x, level); }
    void step() { level = scale(rate); }
};
struct Filter {
    i32 low, band;
    // Damped state-variable filter. Input has 15 significant bits.
    // f <= 1.0 in Q15, damping between 0.16 and 0.9.
    i32 pass(i32 x, i32 f, i32 damping) {
        low += frac(band, f);
        band += frac(x - low - frac(band, damping), f);
        return band;
    }
};
struct State {
    u32 phase[6], delta[6];
    Env amp, snap, sweep, tail;
    u32 seed, next, repeat, wait;
    i32 pitch, body, colour, bite, extra, mix, bend, lp, hp;
    Filter filter;
    void reset(u32 pitchKnob) {
        seed = 17298351;
        pitch = tuning[pitchKnob];
        lp = hp = filter.low = filter.band = 0;
        wait = 0;
        for (u32 i = 0; i < 6; ++i) phase[i] = 0;
    }
    i32 noise() {
        seed = seed * 1664525u + 1013904223u;
        return i32(seed) >> 16;
    }
    i32 sin(u32 i, u32 offset = 0) {
        phase[i] += delta[i] + offset;
        return wave(phase[i]);
    }
    i32 smooth(i32 x, i32 a) {
        lp += frac(x - lp, a);
        return lp;
    }
    i32 high(i32 x, i32 a) {
        hp += frac(x - hp, a);
        return x - hp;
    }
};
// Each renderer advances a 32-frame sub-block. Knobs are latched on a hit.
inline bool idle(const State& s) { return s.wait == 0; }

template<bool nine>
inline void kick(State& v, const u32* p) {
    v.reset(p[0]);
    v.delta[0] = v.pitch * (nine ? 56 : 50);
    const u32 d = p[1];
    const i32 pitch = i32(p[0]) - 64;
    const i32 loss = pitch*5/16 + (pitch > 38 ? (pitch-38)*3/4 : 0);
    const i32 length = d < 32 ? 111 + d*5/4 : 135 + d/2;
    v.amp.set(nine ? 132 + d*3/8 : length - loss);
    v.snap.set(nine ? 51 : 35);
    v.sweep.set(nine ? 85 + p[3]*3/8 : 57 + p[4]/2);
    const i32 depth = i32(p[5]);
    const i32 range = nine ? 36 + depth/2 + (depth*depth >> 7) : 18 + i32(p[4])/2;
    v.bend = (i32(v.delta[0]) >> 5) * range;
    v.bite = 480 + i32(p[2])*(nine ? 30 : 52);
    v.colour = nine ? 12000 : 2400 + i32(p[3])*212;
    v.body = nine ? 30100 + i32(p[4])*29 : 26800;

    v.phase[0] = nine ? 0x09000000 : 0x12800000;
}
template<bool nine>
inline void kickBlock(State& v, i32* out) {
    if (nine && v.amp.level < 0x1c000000) v.amp.rate -= 37000;
    for (u32 i=0; i<32; ++i) {
        const i32 bend = v.sweep.scale(v.bend) + v.snap.scale(i32(v.delta[0])*4);
        const i32 sine = v.sin(0, u32(bend));
        const i32 shell = nine ? (sine * v.body >> 15) : frac(sine, v.body);
        const i32 tap = v.snap.scale(frac(v.noise(), v.bite));
        out[i] = shape(v.smooth(v.amp.scale(shell) + tap, v.colour));
        v.amp.step(); v.snap.step(); v.sweep.step();
    }
}

template<bool nine>
inline void snare(State& v, const u32* p) {
    v.reset(p[0]);
    if (nine) v.pitch = 65000 + i32(p[0])*508;
    v.delta[0] = v.pitch * (nine ? 184 : 249);
    v.delta[1] = v.pitch * (nine ? 250 + p[4]*5/8 : 498);
    v.bend = nine ? (i32(v.delta[0]) >> 8) * i32(p[5]) : i32(v.delta[0]) >> 3;
    v.amp.set(nine ? (p[1] < 56 ? 82 + p[1]*4/5 : 126 + (p[1]-56)*3/8) : 107 + p[1]/8);
    v.snap.set(nine ? (p[1] < 67 ? 144 : 144 + (p[1]-67)/3) : 82 + p[1]/2);
    v.sweep.set(nine ? 92 : 57);
    v.bite = (nine ? 0 : 800) + i32(p[2])*(nine ? 108 : 153);
    v.colour = 5400 + i32(p[3])*154;
    v.mix = 3900 + i32(p[3])*(nine ? 98 : 52);
    v.body = (nine ? 27467 : 17500) - i32(p[2])*60;
}
inline void snareBlock(State& v, i32* out) {
    for (u32 i=0; i<32; ++i) {
        const u32 rise = v.sweep.scale(v.bend);
        const i32 a = v.sin(0,rise);
        const i32 shell = a + frac(v.sin(1,rise + (rise>>1)) - a, v.mix);
        const i32 n = v.noise();
        const i32 wire = v.filter.pass(n, v.colour, 22200);
        const i32 snap = v.high(v.smooth(wire + (n >> 2), 19600), 5900);
        out[i] = shape(v.amp.scale(frac(shell, v.body)) + v.snap.scale(frac(snap, v.bite)));
        v.amp.step(); v.snap.step(); v.sweep.step();
    }
}
} }
