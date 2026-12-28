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

// The TX8 starts with a small downward pitch arc. The TX9 has a
// separate lower membrane and a much steeper bend during the strike.
template<bool nine>
inline void tom(State& v, const u32* p) {
    v.reset(p[0]);
    constexpr i32 roots[] = {91, 140, 191, 201, 291, 425};
    constexpr i32 toms[] = {96, 120, 142};
    if (nine) v.pitch = 68100 + i32(p[0])*460;
    constexpr u32 length[] = {159, 146, 138, 159, 137, 139};
    const u32 t = nine ? p[4] : p[5];
    const bool conga = t >= 3;
    const i32 detune = nine ? 0 : i32(p[4]) - 64;
    if (!nine) {
        const i32 drive = i32(p[3]) - 64;
        v.pitch += (v.pitch >> 10) * (2*detune + (detune > 0 ? detune/3 : 0) + drive/2);
    }
    v.delta[0] = v.pitch * (nine ? toms[t] : roots[t]);
    v.delta[1] = (v.delta[0] >> 8) * (nine ? 174 : 474 + p[4]);
    // The upper half of DEC extends the TX8 resonator substantially.
    const i32 d = i32(p[1]) - 64;
    const i32 stretch = d >= 0 ? d : conga ? d*2/3 : d/4;
    const i32 ringing = i32(length[t]) + stretch - (i32(p[0])-64)*5/16;
    const i32 sustain = ringing > 240 ? 240 : ringing;
    v.amp.set(nine ? (t == 0 ? 170 : 158) + d/7 : sustain);
    v.snap.set((nine ? 127 : 61) + p[1]/5);
    v.sweep.set(nine ? 132 : sustain - (conga ? 10 : 6));
    v.tail.set(nine ? 224 : 120);
    const i32 sweep = nine ? i32(p[3])*2 : conga ? i32(p[3])*3/8 : i32(p[3])*4/5;
    v.bend = (i32(v.delta[0]) >> 8)*sweep;
    v.colour = nine ? -16100 : 500 + i32(p[3])*24;
    v.bite = (nine ? 48 + i32(t)*6 : conga ? 9 : 20)*i32(p[2]);
    v.body = nine ? 30667 : t == 4 ? 16300 : 25567;
    v.mix = nine ? 9467 : 0;
    v.next = nine ? 1 : 0;
    v.extra = nine ? 5600 : 5117;
    v.repeat = nine ? 3 : 1;
    v.phase[1] = nine ? 0x14000000u : 0x85000000u;
}
inline void tomBlock(State& v, i32* out) {
    if (v.next && v.amp.level < 0x0c000000) v.amp.rate -= 9200;
    for (u32 i=0; i<32; ++i) {
        const u32 rise = v.sweep.scale(v.bend);
        const i32 over = v.tail.scale(frac(v.sin(1, rise >> 3), v.colour));
        const i32 drum = frac(v.sin(0, rise), v.body) + over;
        const i32 n = v.snap.scale(frac(v.smooth(v.noise(), v.extra), v.bite));
        const i32 bloom = drum - v.snap.scale(frac(drum, v.mix));
        const i32 hit = v.amp.scale(bloom) + n;
        // Even partial from asymmetric compression of the drum head.
        const i32 square = ((hit >> 1) * (hit >> 1) >> 16)*i32(v.repeat);
        out[i] = shape(hit + v.high(square, 540));
        v.amp.step(); v.snap.step(); v.sweep.step(); v.tail.step();
    }
}
} }
