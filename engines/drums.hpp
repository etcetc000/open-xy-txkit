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
// An overdriven rim and a shorter edge mode excite the drum body.
inline void rim8(State& s, const u32* p) {
    s.reset(p[0]);
    const i32 x = i32(p[0])-64, d = i32(p[1])-64, t = i32(p[2]);
    s.delta[0] = s.pitch*1791;
    s.delta[1] = s.pitch*511;
    s.delta[2] = s.pitch*3240;
    s.phase[0] = 0x01000000u*u32(154);
    s.phase[1] = 0x01000000u*u32(-25);
    s.phase[2] = 0x01000000u*u32(164);
    const i32 time = (d - 7*x)/64;
    s.amp.set(51+time);
    s.snap.set(55+time);
    s.sweep.set(54+time);
    s.body = 11336 - t*27;
    s.bite = 13030 - t*124;
    s.mix = 10566;
    s.colour = 13839;
    s.extra = 26742 - d*42;
    s.bend = 5166;
}
inline void rim8Block(State& s, i32* out) {
    for (u32 i=0; i<32; ++i) {
        const i32 carrier = s.sin(0);
        const i32 rim = s.amp.scale(frac(carrier,s.body) + (carrier < 0 ? -s.colour : s.colour));
        const i32 shell = s.snap.scale(frac(s.sin(1),s.bite));
        const i32 strike = s.sweep.scale(frac(s.sin(2),s.mix) + frac(s.noise(),s.bend));
        const i32 hit = rim + shell + strike;
        const i32 drive = hit + ((hit*60) >> 4);
        const i32 clip = drive > 32000 ? 32000 : drive < -32000 ? -32000 : drive;
        out[i] = s.smooth(clip,s.extra)*175;
        s.amp.step(); s.snap.step(); s.sweep.step();
    }
}

// Three resonances feed the same soft limiter. Damping the shell
// independently leaves the stick audible at high tone settings.
inline void rim9(State& s, const u32* p) {
    s.reset((p[0]+64)>>1);
    const i32 pitch = s.pitch + ((p[0]&1) ? s.pitch/184 : 0);
    const i32 x = i32(p[0])-64, d = i32(p[1])-64, t = i32(p[2]);
    s.delta[0] = pitch*216;
    s.delta[1] = pitch*493;
    s.delta[2] = pitch*1045;
    s.phase[0] = 0x01000000u*u32(26);
    s.phase[1] = 0x01000000u*u32(61);
    s.phase[2] = 0x01000000u*u32(-12);
    const i32 shapeTime = (2*d - 6*x)/64;
    s.amp.set(90 + shapeTime);
    s.snap.set(80 + shapeTime);
    s.sweep.set(67 + shapeTime);
    s.tail.set(78 + shapeTime);
    s.body = 26058 - t*161;
    s.bite = 17930 - t*14;
    s.mix = 26500 + t*47;
    s.colour = 23379;
    s.extra = 27861 - d*22;
}
inline void rim9Block(State& s, i32* out) {
    for (u32 i=0; i<32; ++i) {
        const i32 drum = s.amp.scale(frac(s.sin(0),s.body));
        const i32 shell = drum - frac(s.tail.scale(drum),s.colour);
        const i32 rim = s.snap.scale(frac(s.sin(1),s.bite));
        const i32 stick = s.sweep.scale(frac(s.sin(2),s.mix));
        const i32 a = shell + rim + stick;
        const i32 drive = a + ((a*35) >> 4);
        const i32 limited = shape(drive) >> 8;
        out[i] = s.smooth(limited,s.extra)*164;
        s.amp.step(); s.snap.step(); s.sweep.step(); s.tail.step();
    }
}

// The head relaxes as the hit decays. A driven, symmetric resonator
// adds a short third harmonic without a second free-running oscillator.
inline void tom8(State& s, const u32* p) {
    s.reset(p[0]);
    constexpr i32 roots[] = {91, 140, 191, 201, 291, 426};
    constexpr i32 length[] = {160, 147, 140, 161, 140, 140};
    constexpr i32 levels[] = {20900, 20300, 24900, 24100, 17000, 24900};
    const u32 t = p[5];
    const bool conga = t >= 3;
    const i32 x = i32(p[0])-64, d = i32(p[1])-64;
    const i32 drive = i32(p[3])-64, tune = i32(p[4])-64;
    const i32 shift = tune*29 + tune*tune/16 + drive*12;
    const i32 pitch = s.pitch + ((s.pitch*shift) >> 14);
    s.delta[0] = pitch*roots[t];
    const i32 shortTime = !conga ? d*5/16 : d*(t == 4 ? 83 : 120)/(85-d);
    const i32 time = length[t] + (d >= 0 ? d*33/32 : shortTime)
                   - (x*5+8)/16 - (x > 0 && d > 0 ? x*d/640 : 0);
    const i32 decay = time > 240 ? 240 : time;
    s.amp.set(decay);
    s.sweep.set(decay-6);
    s.snap.set(conga ? 64 : 68 + p[2]/3 + p[1]/5);
    const i32 depth = (t < 3 ? 52 : t == 3 ? 20 : 15);
    s.bend = (i32(s.delta[0]) >> 14)*i32(p[3])*depth;
    const i32 excitation = (levels[t]*(128+drive) >> 7)*(256+tune) >> 8;
    const i32 level = excitation*(128+x+x*x/180) >> 7;
    const i32 noise = i32(p[2])*i32(p[2]);
    const i32 limit = conga ? 31800 : 31700 - noise/2;
    const i32 amp = conga ? level : (level*((45056-noise) >> 2) >> 13) - level/4;
    s.body = amp > limit ? limit : amp;
    s.colour = i32(p[3]) * (conga ? (t == 3 ? 12 : 8) : 21);
    s.bite = noise >> (conga ? 9 : 3);
    s.phase[0] = 0x12000000u;
}
inline void tom8Block(State& s, i32* out) {
    for (u32 i=0; i<32; ++i) {
        const i32 a = s.sin(0, s.sweep.scale(s.bend));
        const i32 third = 3*a - 4*frac(frac(a,a),a);
        const i32 drum = a + s.sweep.scale(frac(third,s.colour));
        const i32 n = s.snap.scale(frac(s.smooth(s.noise(),1250),s.bite));
        const i32 level = s.amp.scale(s.body);
        out[i] = ((drum*level) >> 7) + n*256;
        s.amp.step(); s.sweep.step(); s.snap.step();
    }
}

// Two resonant heads share a strike. The lower head responds
// more slowly. A short burst of filtered noise supplies the attack.
inline void head9(State& s, const u32* p) {
    s.reset(p[0]);
    const u32 t = p[4];
    const i32 d = i32(p[1])-64;
    const i32 pitch = 97392 + (i32(p[0])-64)*466;
    const i32 root = (4 + i32(t))*242;
    s.delta[0] = (pitch*root >> 3);
    s.delta[1] = (s.delta[0] >> 8)*171;
    const i32 time = (t ? 155 : 167) + (d < 0 ? d*15/64 : d*8/64);
    s.amp.set(time);
    s.snap.set(133);
    s.sweep.set(142);
    s.tail.set(102);
    s.bend = (i32(s.delta[0]) >> 11)*(74 + i32(p[3])*13);
    s.phase[1] = 0x01000000u*u32(5);
    s.colour = 29546;
    s.body = 28978;
    s.bite = i32(p[2])*86;
    s.mix = 18179;
    s.extra = 3523;
}
inline void head9Block(State& s, i32* out) {
    if (s.amp.level < 0x0c000000) s.amp.rate -= 6186;
    for (u32 i=0; i<32; ++i) {
        const i32 rise = s.sweep.scale(s.bend);
        const i32 a = frac(s.sin(0,rise),s.body);
        const i32 b = frac(s.sin(1),s.colour);
        const i32 drum = a - b;
        const i32 n = s.snap.scale(frac(s.smooth(s.noise(),s.extra),s.bite));
        const i32 bloom = drum - s.tail.scale(frac(drum,s.mix));
        const i32 hit = s.amp.scale(bloom) + n;
        const i32 square = ((hit >> 1) * (hit >> 1) >> 16)*6;
        out[i] = shape(hit + s.high(square, 150));
        s.amp.step(); s.snap.step(); s.sweep.step(); s.tail.step();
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
inline void trigger(State& s, const u32* p) { synth::tom8(s,p); }
inline void render(State& s, i32* out) { synth::tom8Block(s,out); }
}
namespace tx9xt {
using synth::State;
using synth::idle;
inline void trigger(State& s, const u32* p) { synth::head9(s,p); }
inline void render(State& s, i32* out) { synth::head9Block(s,out); }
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
// A struck bar has one strong mode. Higher pitches ring down faster.
// GATE controls when the damper touches the bar, independently of DEC.
inline void trigger(State& s, const u32* p) {
    s.reset(p[0]);
    const i32 x = i32(p[0]) - 64;
    const i32 length = 99*128 + (i32(p[1])-64)*80 - x*67 + x*(x+64)/48;
    const i32 ix = length >> 7;
    const i32 a = synth::falls[ix], b = synth::falls[ix+1];
    s.amp.level = 0x7fffffff;
    s.amp.rate = a + (((b-a)*(length & 127)) >> 7);
    const i32 nominal = 2529*s.pitch + (s.pitch >> 1);
    s.delta[0] = nominal + opxy::q31::multiply(nominal, (0x7fffffff-s.amp.rate) >> 1);
    s.phase[0] = 0x40000000u - (s.delta[0] >> 1);
    const i32 weight = s.pitch*212 >> 9;
    s.body = weight < 29500 ? weight : 29500 + (s.pitch >> 7);
    const i32 t = synth::tuning[p[2]] >> 3;
    s.next = opxy::q31::multiply(t*t, 22090);
    // Combine a fast contact, a slower damper and a faint residual ring.
    const u32 time = (p[2]*5 + 4)/8;
    s.snap.set(3 + time);
    for (int i=0; i<4; ++i) s.snap.rate = opxy::q31::multiply(s.snap.rate,s.snap.rate);
    s.sweep.set(7 + time);
    s.sweep.rate = opxy::q31::multiply(s.sweep.rate,s.sweep.rate);
    s.tail.set(48 + time);
}
inline void render(State& s, i32* out) {
    for (u32 i=0; i<32; ++i) {
        if (s.next) --s.next;
        else {
            s.snap.step();
            s.sweep.step();
            s.tail.step();
        }
        const i32 gate = (s.snap.level >> 8)*187 + (s.sweep.level >> 8)*56
                       + (s.tail.level >> 8)*9 + 0x01000000;
        const i32 level = s.amp.scale(gate);
        const i32 tone = s.sin(0)*s.body;
        out[i] = opxy::q31::multiply(tone, level) >> 7;
        s.amp.step();
    }
}
}
namespace tx8rs {
using synth::State;
using synth::idle;
inline void trigger(State& s, const u32* p) { synth::rim8(s,p); }
inline void render(State& s, i32* out) { synth::rim8Block(s,out); }
}
namespace tx9rs {
using synth::State;
using synth::idle;
inline void trigger(State& s, const u32* p) { synth::rim9(s,p); }
inline void render(State& s, i32* out) { synth::rim9Block(s,out); }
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
