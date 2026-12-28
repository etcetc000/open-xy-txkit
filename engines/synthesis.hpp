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
        pitch = 60271 + i32(pitchKnob) * 580;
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
    v.amp.set((nine ? 99 : 120) + p[1] * 3 / 4);
    v.snap.set(nine ? 47 : 38);
    v.sweep.set(nine ? 71 + p[3] / 2 : 57 + p[4] / 2);
    v.bend = i32(v.delta[0]) * (nine ? 20 + i32(p[5]) : 18 + i32(p[4])/2) / 32;
    v.bite = 1200 + i32(p[2])*174;
    v.colour = nine ? 18000 : 2400 + i32(p[3])*212;
    v.body = nine ? 22000 + i32(p[4])*178 : 27600;
    v.phase[0] = nine ? 0x09000000 : 0x12800000;
}
template<bool nine>
inline void kickBlock(State& v, i32* out) {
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
    v.delta[0] = v.pitch * (nine ? 178 : 217);
    v.delta[1] = v.pitch * (nine ? 228 + p[4]*5/8 : 355);
    v.bend = nine ? (i32(v.delta[0]) >> 8) * i32(p[5]) : i32(v.delta[0]) >> 3;
    v.amp.set((nine ? 110 : 101) + p[1]/3);
    v.snap.set((nine ? 98 : 88) + p[1]*2/3);
    v.sweep.set(nine ? 92 : 57);
    v.bite = 2400 + i32(p[2])*196;
    v.colour = 5400 + i32(p[3])*154;
    v.mix = 4700 + i32(p[3])*128;
    v.body = 23500 - i32(p[2])*83;
}
inline void snareBlock(State& v, i32* out) {
    for (u32 i=0; i<32; ++i) {
        const u32 rise = v.sweep.scale(v.bend);
        const i32 a = v.sin(0,rise);
        const i32 shell = a + frac(v.sin(1,rise + (rise>>1)) - a, v.mix);
        const i32 n = v.noise();
        const i32 wire = v.filter.pass(n, v.colour, 22200);
        const i32 snap = v.high((wire + n) >> 1, 5200);
        out[i] = shape(v.amp.scale(frac(shell, v.body)) + v.snap.scale(frac(snap, v.bite)));
        v.amp.step(); v.snap.step(); v.sweep.step();
    }
}

// The TX8 starts with a small downward pitch arc. The TX9 has a
// separate lower membrane and a much steeper bend during the strike.
template<bool nine>
inline void tom(State& v, const u32* p) {
    v.reset(p[0]);
    constexpr i32 roots[] = {91, 140, 191, 201, 291, 425};
    constexpr i32 toms[] = {95, 117, 140};
    constexpr u32 length[] = {159, 146, 138, 159, 137, 139};
    const u32 t = nine ? p[4] : p[5];
    const bool conga = t >= 3;
    v.delta[0] = v.pitch * (nine ? toms[t] : roots[t]);
    v.delta[1] = (v.delta[0] >> 8) * (nine ? 177 : 440 + p[4]);
    v.amp.set((nine ? (t == 0 ? 166 : 154) : length[t]) + p[1]/2 - 30);
    v.snap.set((nine ? 99 : 54) + p[1]/4);
    v.sweep.set(nine ? 122 : conga ? 136 : 143);
    v.tail.set(nine ? 193 : 109);
    const i32 sweep = nine ? i32(p[3])*2 : conga ? 9 + i32(p[3])/3 : 35 + i32(p[3])/2;
    v.bend = (i32(v.delta[0]) >> 8)*sweep;
    v.colour = nine ? -13800 : 1350 + i32(p[3])*38;
    v.bite = (nine ? 99 + i32(t)*27 : conga ? 8 : 16)*i32(p[2]);
    v.body = nine ? 28400 : t == 4 ? 16300 : 22900;
    v.mix = nine ? 23600 : 0;
    v.extra = nine ? 15100 : 3650;
    v.phase[1] = nine ? 0x14000000u : 0x85000000u;
}
inline void tomBlock(State& v, i32* out) {
    for (u32 i=0; i<32; ++i) {
        const u32 rise = v.sweep.scale(v.bend);
        const i32 over = v.tail.scale(frac(v.sin(1, rise >> 3), v.colour));
        const i32 drum = frac(v.sin(0, rise), v.body) + over;
        const i32 n = v.snap.scale(frac(v.smooth(v.noise(), v.extra), v.bite));
        const i32 bloom = drum - v.snap.scale(frac(drum, v.mix));
        out[i] = shape(v.amp.scale(bloom) + n);
        v.amp.step(); v.snap.step(); v.sweep.step(); v.tail.step();
    }
}
} }
