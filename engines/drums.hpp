#pragma once
#include "synthesis.hpp"

namespace txkit { namespace synth {

// Short, staggered noise bursts excite a band-pass. A second envelope
// opens on the last burst for the diffuse part of the clap.
template<bool nine>
inline void clap(State& v, const u32* p) {
    v.reset(p[0]);
    v.delta[0] = (nine ? 245 : 275) + p[3]*5;
    v.repeat = 1 + (p[2] >> 5);
    v.next = v.delta[0];
    v.wait = v.repeat;
    v.amp.set(56 + p[1]/3);
    v.tail.set((nine ? 139 : 115) + p[4]/2);
    v.colour = (nine ? 2690 : 3490) + i32(p[0])*36;
    v.mix = i32(p[5])*152;
    v.bite = nine ? 16400 : 12600;
}
inline void clapBlock(State& v, i32* out) {
    for (u32 i = 0; i < 32; ++i) {
        if (v.repeat && --v.next == 0) {
            v.wait = --v.repeat;
            v.next = v.delta[0];
            v.amp.level = 0x7fffffff;
        }
        const i32 n = v.noise();
        const i32 band = v.filter.pass(n, v.colour, v.bite);
        const i32 splash = v.high(band + (n >> 4), 2900);
        const i32 room = v.repeat ? 0 : v.tail.scale(frac(splash, v.mix));
        out[i] = shape(v.amp.scale(splash) + room);
        v.amp.step();
        if (!v.repeat) v.tail.step();
    }
}

// The stick, shell and rim decay at different rates. The short rim
// mode gets most of the initial energy. Only the shell persists.
template<bool nine, bool clave = false>
inline void wood(State& v, const u32* p) {
    v.reset(p[0]);
    v.delta[0] = v.pitch * (clave ? 2460 : nine ? 220 : 548);
    v.delta[1] = v.pitch * (clave ? 3850 : nine ? 1050 : 1795);
    v.delta[2] = v.pitch * (clave ? 5090 : nine ? 486 : 464);
    v.amp.set((clave ? 76 : nine ? 80 : 45) + p[1]/2);
    v.snap.set((clave ? 36 : nine ? 52 : 42) + p[1]/3);
    v.sweep.set(clave ? 26 + p[2]/2 : (nine ? 63 : 39) + p[1]/4);
    v.extra = nine ? 23800 : 0;
    v.mix = clave ? 3900 : (nine ? 21000 : 26400) + i32(p[2])*135;
    v.bite = clave ? 3000 + i32(p[2])*73 : nine ? 18400 : 11300;
    v.body = clave ? 26100 : (nine ? 27900 : 17800) - i32(p[2])*69;
    v.phase[2] = nine ? 0x56000000u : 0x91000000u;
}
inline void woodBlock(State& v, i32* out) {
    for (u32 i=0; i<32; ++i) {
        const i32 shell = v.amp.scale(frac(v.sin(0), v.body));
        const i32 rim = v.snap.scale(v.sin(1)) * v.mix >> 15;
        const i32 strike = v.sweep.scale(frac(v.sin(2), v.bite) + (v.noise() >> 4));
        out[i] = shape(shell - v.snap.scale(frac(shell, v.extra)) + rim + strike);
        v.amp.step(); v.snap.step(); v.sweep.step();
    }
}
inline void shaker(State& v, const u32* p) {
    v.reset(p[0]);
    v.amp.set(75 + p[1]/2);
    v.snap.set(16 + p[2]*3/4);
    v.colour = 17700 + i32(p[0])*112;
    v.wait = 1;
}
inline void shakerBlock(State& v, i32* out) {
    for (u32 i=0; i<32; ++i) {
        const i32 n = v.noise();
        const i32 seeds = v.high(v.filter.pass(n,v.colour,19600) + (n >> 1),21200);
        out[i] = shape(v.amp.scale(2*(seeds - v.snap.scale(seeds))));
        v.amp.step(); v.snap.step();
    }
    if (v.snap.level < 0x03000000) v.wait = 0;
}

inline void bell(State& v, const u32* p) {
    v.reset(p[0]);
    v.delta[0] = 539*v.pitch;
    v.delta[1] = (740 + p[2])*v.pitch;
    v.amp.set(133 + p[1]/2);
    v.snap.set(95);
    v.bend = i32(p[3])*69000;
}
inline void bellBlock(State& v, i32* out) {
    for (u32 i=0; i<32; ++i) {
        const i32 drop = v.snap.scale(v.bend);
        v.phase[0] += v.delta[0] + drop;
        v.phase[1] += v.delta[1] + drop;
        const i32 a = i32(v.phase[0]) < 0 ? -9500 : 9500;
        const i32 b = i32(v.phase[1]) < 0 ? -9200 : 9200;
        const i32 ring = v.filter.pass(a+b, 12200, 14200);
        const i32 x = v.smooth(a + b + (ring >> 1), 15700);
        out[i] = shape(v.amp.scale(x) + v.snap.scale(ring >> 1));
        v.amp.step(); v.snap.step();
    }
}

template<bool cymbal>
inline void metal(State& v, const u32* p) {
    v.reset(p[0]);
    constexpr u32 root[] = {207, 302, 366, 412, 524, 801};
    for (u32 i=0; i<6; ++i) {
        v.delta[i] = root[i]*v.pitch;
        v.phase[i] = 0x64821667u*i;
    }
    [[maybe_unused]] const bool open = !cymbal && p[2] != 0;
    v.amp.set((cymbal ? 177 : open ? 146 : 79) + p[1]/2);
    v.snap.set((cymbal ? 103 : 75) + p[1]/3);
    v.colour = cymbal ? 11300 + i32(p[2])*123 : 21500;
    v.body = cymbal ? 0 : open ? 2 : 1;
    v.mix = cymbal ? 8200 + i32(p[2])*121 : open ? 23000 : 15100;
}
// Count negative oscillator halves in pairs. A pass keeps both phase
// accumulators and increments in registers for the whole sub-block.
template<unsigned j>
inline void squarePair(State& v, i32* out) {
    u32 a = v.phase[j], b = v.phase[j+1];
    const u32 da = v.delta[j], db = v.delta[j+1];
    for (u32 i = 0; i < 32; ++i) {
        a += da;
        b += db;
        out[i] = (j ? out[i] : 0) + i32((a >> 31) + (b >> 31));
    }
    v.phase[j] = a;
    v.phase[j+1] = b;
}
inline void metalBlock(State& v, i32* out) {
    squarePair<0>(v, out);
    squarePair<2>(v, out);
    squarePair<4>(v, out);
    for (u32 i=0; i<32; ++i) {
        const i32 raw = (3 - out[i]) * 14400;
        // One pole removes the square fundamentals. The second difference
        // emphasizes the stick impact while the lower band rings on.
        const i32 bright = v.high(raw, v.colour);
        const i32 upper = bright - v.smooth(bright, 22300);
        const i32 mix = bright + frac(upper - bright, v.mix);
        const i32 ring = v.filter.pass(bright, 32000, 7300);
        const i32 strike = v.snap.scale(upper);
        const i32 metal = v.amp.scale(mix + frac(ring, v.mix) * 2) + strike;
        out[i] = shape(metal + ((metal * v.body * 3) >> 2));
        v.amp.step(); v.snap.step();
    }
}
} // synth

namespace tx8bd {
using synth::State;
using synth::idle;
inline void trigger(State& s, const u32* p) { synth::kick<false>(s,p); }
inline void render(State& s, i32* out) { synth::kickBlock<false>(s,out); }
}
namespace tx9bd {
using synth::State;
using synth::idle;
inline void trigger(State& s, const u32* p) { synth::kick<true>(s,p); }
inline void render(State& s, i32* out) { synth::kickBlock<true>(s,out); }
}
namespace tx8sd {
using synth::State;
using synth::idle;
inline void trigger(State& s, const u32* p) { synth::snare<false>(s,p); }
inline void render(State& s, i32* out) { synth::snareBlock(s,out); }
}
namespace tx9sd {
using synth::State;
using synth::idle;
inline void trigger(State& s, const u32* p) { synth::snare<true>(s,p); }
inline void render(State& s, i32* out) { synth::snareBlock(s,out); }
}
namespace tx8xt {
using synth::State;
using synth::idle;
inline void trigger(State& s, const u32* p) { synth::tom<false>(s,p); }
inline void render(State& s, i32* out) { synth::tomBlock(s,out); }
}
namespace tx9xt {
using synth::State;
using synth::idle;
inline void trigger(State& s, const u32* p) { synth::tom<true>(s,p); }
inline void render(State& s, i32* out) { synth::tomBlock(s,out); }
}
namespace tx8cp {
using synth::State;
using synth::idle;
inline void trigger(State& s, const u32* p) { synth::clap<false>(s,p); }
inline void render(State& s, i32* out) { synth::clapBlock(s,out); }
}
namespace tx9cp {
using synth::State;
using synth::idle;
inline void trigger(State& s, const u32* p) { synth::clap<true>(s,p); }
inline void render(State& s, i32* out) { synth::clapBlock(s,out); }
}
namespace tx8cl {
using synth::State;
using synth::idle;
inline void trigger(State& s, const u32* p) { synth::wood<false,true>(s,p); }
inline void render(State& s, i32* out) { synth::woodBlock(s,out); }
}
namespace tx8rs {
using synth::State;
using synth::idle;
inline void trigger(State& s, const u32* p) { synth::wood<false>(s,p); }
inline void render(State& s, i32* out) { synth::woodBlock(s,out); }
}
namespace tx9rs {
using synth::State;
using synth::idle;
inline void trigger(State& s, const u32* p) { synth::wood<true>(s,p); }
inline void render(State& s, i32* out) { synth::woodBlock(s,out); }
}
namespace tx8ma {
using synth::State;
using synth::idle;
inline void trigger(State& s, const u32* p) { synth::shaker(s,p); }
inline void render(State& s, i32* out) { synth::shakerBlock(s,out); }
}
namespace tx8cb {
using synth::State;
using synth::idle;
inline void trigger(State& s, const u32* p) { synth::bell(s,p); }
inline void render(State& s, i32* out) { synth::bellBlock(s,out); }
}
namespace tx8cy {
using synth::State;
using synth::idle;
inline void trigger(State& s, const u32* p) { synth::metal<true>(s,p); }
inline void render(State& s, i32* out) { synth::metalBlock(s,out); }
}
namespace tx8hh {
using synth::State;
using synth::idle;
inline void trigger(State& s, const u32* p) { synth::metal<false>(s,p); }
inline void render(State& s, i32* out) { synth::metalBlock(s,out); }
}
} // txkit
