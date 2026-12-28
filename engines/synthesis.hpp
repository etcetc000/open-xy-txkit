#pragma once
#include "waves.hpp"

// Fixed-point percussion building blocks. All arithmetic is per voice.
// Phase is a wrapping uint32 cycle at 44100 Hz. Audio stays in Q15 until
// the output shaper expands it to the kit's Q23 bus.
namespace txkit { namespace synth {

inline i32 interpolate(const i16* table, u32 phase) {
    const u32 i = phase >> 24;
    const i32 a = table[i];
    return a + ((table[i+1] - a) * i32((phase >> 12) & 4095) >> 12);
}
inline i32 wave(u32 phase) { return interpolate(cycle,phase); }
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

// A pulse of filtered noise precedes the driven oscillator. The pitch
// returns exponentially, while the level stays high until the release.
inline i32 timeCurve(i32 x, i32 a, i32 b, i32 c, i32 d, i32 e, i32 f) {
    i32 y = a;
    y = b + (y*x>>6); y = c + (y*x>>6);
    y = d + (y*x>>6); y = e + (y*x>>6);
    y = f + (y*x>>6);
    return y;
}
inline void kick9(State& v, const u32* p) {
    v.reset(p[0]);
    const i32 d = i32(p[1])-64;
    const i32 release = timeCurve(d,-6,-220,-230,868,2284,2022);
    const i32 s = i32(p[3])-64;
    const i32 sweep = timeCurve(s,-171,290,2197,4736,5938,7745);
    v.amp.level = v.sweep.level = 0x7fffffff;
    v.amp.rate = 0x7fffffff - 0x7fffffff/release;
    v.sweep.rate = 0x7fffffff - (0x7fffffff/sweep)*16;
    v.delta[0] = v.pitch*56 + (v.pitch>>6);
    const i32 span = timeCurve(s,0,0,-30,2,152,3435);
    const i32 depth = i32(p[5]) + (p[5]==127);
    v.bend = (v.pitch>>5)*((span*depth)>>5);
    v.phase[0] = (v.delta[0]+v.bend)>>1;
    v.colour = timeCurve(d,0,0,41,-134,-568,1133);
    v.body = 32750 + v.colour - (127-i32(p[1]))*4;
    v.delta[1] = p[4]>>4;
    v.mix = (p[4]&15)<<11;
    v.bite = 6300*221/(221-i32(p[2]));
    v.snap.set(37);
    v.next = 0;
}
inline void kick9Block(State& v, i32* out) {
    const u32 row = v.delta[1]*257;
    for (u32 i=0; i<32; ++i) {
        const u32 age = v.next++;
        i32 hit = 0;
        if (age<608) {
            if (age==91) v.snap.level=0x7fffffff;
            const i32 n = v.smooth(v.noise(),12000);
            const i32 offset = age<91 ? -(age<15 ? i32(age)*1450 : 21750) : 30300;
            hit = frac(v.snap.scale(offset + (n>>1)),v.bite);
            v.snap.step();
        }
        if (age>=88) {
            v.phase[0] += v.delta[0] + v.sweep.scale(v.bend);
            const i32 a = interpolate(kickCurve+row,v.phase[0]);
            const i32 b = interpolate(kickCurve+row+257,v.phase[0]);
            const i32 carrier = a + frac(b-a,v.mix);
            const i32 level = v.amp.scale(v.body)-v.colour;
            if (level>0) hit += (carrier*level)>>15;
            v.sweep.step();
            if (age>=1745) v.amp.step();
        }
        out[i]=(hit< -32767 ? -32767 : hit>32767 ? 32767 : hit)*256;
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
