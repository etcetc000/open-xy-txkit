#pragma once
#include "synthesis.hpp"

namespace txkit { namespace synth {

// Short, staggered noise bursts excite a band-pass. A second envelope
// opens on the last burst for the diffuse part of the clap.
template<bool nine>
inline void clap(State& v, const u32* p) {
    v.reset(p[0]);
    v.delta[0] = (nine ? 281 : 436) + p[3]*3;
    v.repeat = 3 + (p[2] >> 5);
    v.next = v.delta[0];
    v.wait = v.repeat;
    v.amp.set((nine ? 44 : 53) + p[1]/4);
    v.tail.set(nine ? 173 + p[4]/9 : 102 + p[1]/2 + p[4]/6);
    v.colour = (v.pitch >> 8)*(nine ? 12 : 17);
    v.mix = nine ? 17633 + i32(p[5])*31 : 18200 + i32(p[5])*30;
    v.bite = nine ? 15367 : 13100;
    v.extra = nine ? 3990 : 23200;
    v.body = nine ? 31000 : 32000;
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
        const i32 splash = v.high(band + (n >> 4), 3300);
        const i32 room = v.repeat ? 0 : v.tail.scale(frac(v.smooth(splash,v.extra), v.mix));
        out[i] = shape(v.amp.scale(frac(splash, v.body)) + room);
        v.amp.step();
        if (!v.repeat) v.tail.step();
    }
}

// The stick, shell and rim decay at different rates. The short rim
// mode gets most of the initial energy. Only the shell persists.
template<bool nine, bool clave = false>
inline void wood(State& v, const u32* p) {
    v.reset(p[0]);
    if (nine) v.pitch = 68800 + i32(p[0])*453;
    v.delta[0] = v.pitch * (clave ? 2532 : nine ? 220 : 551);
    v.delta[1] = v.pitch * (clave ? 3850 : nine ? 1050 : 1795);
    v.delta[2] = v.pitch * (clave ? 5090 : nine ? 486 : 464);
    const u32 gate = 65 + (p[2] < 64 ? p[2]*9/16 : 36 + (p[2]-64)/9);
    const u32 decay = 62 + p[1]*5/8;
    v.amp.set(clave ? (decay < gate ? decay : gate) : (nine ? 90 : 52) + p[1]/6);
    v.snap.set((clave ? 41 : nine ? 60 : 53) + p[1]/7);
    v.sweep.set(clave ? 19 + p[2]/4 : (nine ? 66 : 42) + p[1]/9);
    v.extra = nine ? 28067 : 0;
    v.colour = clave ? 0 : nine ? 3400 : 21100;
    v.lp = nine || clave || p[0] < 77 ? 0 : (i32(p[0])-77)*444;
    v.mix = clave ? 600 : (nine ? 25400 : 22133) + i32(p[2])*135;
    v.bite = clave ? 900 + i32(p[2])*39 : nine ? 22800 : 14767;
    v.body = clave ? 28767 : (nine ? 24833 : 14200) - i32(p[2])*69;
    v.phase[2] = nine ? 0x56000000u : 0x91000000u;
}
inline void woodBlock(State& v, i32* out) {
    for (u32 i=0; i<32; ++i) {
        const i32 shell = v.amp.scale(frac(v.sin(0), v.body));
        const i32 carrier = v.sin(1);
        const i32 edge = carrier < 0 ? -v.colour : v.colour;
        const i32 rim = (v.snap.scale(carrier + edge) >> 1) * v.mix >> 14;
        const i32 strike = v.sweep.scale(frac(v.sin(2), v.bite) + (v.noise() >> 4));
        const i32 hit = shell - v.snap.scale(frac(shell, v.extra)) + rim + strike;
        out[i] = shape(hit - frac(hit, v.lp));
        v.amp.step(); v.snap.step(); v.sweep.step();
    }
}
inline void shaker(State& v, const u32* p) {
    v.reset(p[0]);
    // A shaker gathers energy until the beads strike the far wall.
    v.amp.set(35);
    v.snap.set(80 + p[2]/3);
    v.colour = 13900 + i32(p[0])*37;
    v.wait = 432 + p[1]*p[1]*5/16;
}
inline void shakerBlock(State& v, i32* out) {
    for (u32 i=0; i<32; ++i) {
        const i32 n = v.noise();
        const i32 high = v.high(n, 26600);
        const i32 grains = high - v.smooth(high, 23133);
        const i32 seeds = v.filter.pass(grains, 31800, v.colour);
        const i32 hit = (seeds - v.snap.scale(seeds))*2;
        out[i] = shape(v.amp.scale(hit));
        if (v.wait) --v.wait;
        else v.amp.step();
        v.snap.step();
    }
}

inline void bell(State& v, const u32* p) {
    v.reset(p[0]);
    v.delta[0] = 540*v.pitch;
    // The upper partial rises by about a fifth over the detune range.
    v.delta[1] = (800 + (p[2]*(650 + p[2]) >> 8))*v.pitch;
    v.amp.set(128 + p[1]*9/16 + p[3]/8);
    v.snap.set(91);
    v.bend = i32(p[3])*7000;
    v.mix = 28500 - i32(p[3])*200;
}
inline void bellBlock(State& v, i32* out) {
    for (u32 i=0; i<32; ++i) {
        const i32 drop = v.snap.scale(v.bend);
        v.phase[0] += v.delta[0] + drop;
        v.phase[1] += v.delta[1] + drop;
        const i32 a = i32(v.phase[0]) < 0 ? -4200 : 4200;
        const i32 b = i32(v.phase[1]) < 0 ? -5300 : 5300;
        const i32 ring = v.filter.pass(a+b, 8200, 23933);
        const i32 x = v.smooth(a + b + (ring >> 2), 4700);
        out[i] = shape(v.amp.scale(frac(x,v.mix)) + v.snap.scale(x + ring + x - frac(x,v.mix)));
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
    v.amp.set(cymbal ? 177 + p[1]/3 : open ? 142 + (p[1] < 84 ? p[1]/2 : 42 + (p[1]-84)/16) : 69 + p[1]*5/8);
    v.snap.set((cymbal ? 103 : 75) + p[1]/3);
    v.colour = cymbal ? 4600 + i32(p[2])*127 : 26467;
    v.body = cymbal ? 0 : open ? 5 : 3;
    v.mix = cymbal ? 5900 + i32(p[2])*70 : open ? 31200 : 13867;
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
        const i32 upper = bright - v.smooth(bright, 18700);
        const i32 mix = bright + frac(upper - bright, v.mix);
        const i32 ring = v.filter.pass(v.body ? upper : bright, 31387, 6333);
        const i32 strike = v.snap.scale(upper);
        const i32 metal = v.amp.scale((mix >> 1) + frac(ring, v.mix) * 3) + strike;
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
inline void render(State& s, i32* out) { synth::tomBlock<false>(s,out); }
}
namespace tx9xt {
using synth::State;
using synth::idle;
inline void trigger(State& s, const u32* p) { synth::tom<true>(s,p); }
inline void render(State& s, i32* out) { synth::tomBlock<true>(s,out); }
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
