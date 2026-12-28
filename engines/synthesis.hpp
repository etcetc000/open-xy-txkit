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

// The heads pull together around unison. Scale both phase increments by
// one exponential pitch transient and let the smaller head decay first.
inline void snare9(State& v, const u32* p) {
    v.reset(p[0]);
    const i32 d=p[1], s=p[2], t=p[3], m=p[4], b=p[5];
    const i32 pitch=64928+507*i32(p[0]);
    const i32 gap=m-27, width=gap<0 ? -gap : gap;
    const i32 shift=width<9 ? gap*55 : 4493/gap;
    const i32 lower=181*64+shift;
    i32 upper=((tuning[m]>>2)*17261/24348)-shift/2;
    const i32 lock=width<10 ? 64 : width<16 ? (16-width)*10 : 0;
    upper+=((lower-upper)*lock)>>6;
    v.delta[0]=(pitch>>4)*lower>>3;
    v.delta[1]=(pitch>>4)*upper>>2;
    // Keep the initial pitch excursion smaller in the upper register.
    const i32 rise=(6+b*474/100)*(452-i32(p[0]))/388;
    v.delta[2]=(v.delta[0]/259)*rise;
    v.delta[3]=(v.delta[1]/259)*rise;
    v.phase[0]=0u-68356528u;
    v.phase[1]=0u-321283800u;
    v.sweep.level=v.amp.level=v.tail.level=v.snap.level=0x7fffffff;
    v.sweep.rate=2139200000;
    const i32 scale=tuning[d]>>4;
    const i32 decay=(scale*scale/34000)*(1000+d/4)/1000;
    v.amp.rate=0x7fffffff-(0x7fffffff/(decay+16))*32;
    v.tail.rate=0x7fffffff-(0x7fffffff/(decay*8))*32;
    v.phase[2]=1372;
    v.next=0;
    // Filtered wire noise has its own hold and decay. Tone changes the
    // decay time. SNAP changes the level independently of the heads.
    v.repeat=(1230+7*t-t*t/36)>>5;
    const i32 wireDecay=3030+t*11;
    v.snap.rate=0x7fffffff-(0x7fffffff/(wireDecay+16))*32;
    const i32 threshold=2250+8618*256/(256+t*8+t*t/4);
    v.bite=(s*3470/127)*32768/(32768-threshold);
    v.extra=v.bite*threshold>>15;
    v.body=0;
    v.mix=v.colour=0;
    v.bend=2665-(d>95 ? 24*(d-95) : 0);
}
// PCG64 seed 237609. Choose independent starting states by spectral
// fit, keeping both filter histories continuous across 128-frame spans.
constexpr u32 wires9[] = {
    835198581u, 3664106128u, 422039583u, 2944741075u, 355784963u, 174564175u,
    988108389u, 2609486703u, 1274465448u, 1168628037u, 923855570u, 17742803u,
    1577902607u, 1262122189u, 1955780135u, 3526437784u, 4016119260u, 2079030485u,
    2432761240u, 3291215735u, 3602044231u, 3697898383u, 2789560586u, 3115702772u,
    826391612u, 375797942u, 2046050401u, 1411529803u, 1124863935u, 2817545399u,
    2835360692u, 2373915994u, 1132796105u, 3285702565u, 1334801789u, 4153759611u,
    1083371748u, 392754237u, 2098727884u, 3375237973u, 392553467u, 2894319243u,
    3515019895u, 1774008965u, 1656018360u, 24532625u, 2496444195u, 3506839310u,
    871987714u, 2204219268u, 3669158204u, 3042600572u, 3797202793u, 733450645u,
    2719467215u, 2107920747u, 3309574676u, 3305325464u, 2096189085u, 3618092953u,
    2648910293u, 3948928737u, 1834135293u, 92812003u, 2783849806u, 2882460728u,
    1039235167u, 3219603481u, 1746363574u, 636432564u, 1236223970u, 4274255279u,
    2883556916u, 548167623u, 3572914510u, 2117291491u, 3097771614u, 4061063642u,
    3464293684u, 3878416201u, 2488851768u, 1153213260u, 1591987940u, 1271283431u,
    432397132u, 981520738u, 62473744u, 3483298241u, 1582616514u, 1543429574u,
    3552854006u, 404852191u, 946209894u, 452770140u, 3252132261u, 3212006462u,
    3241342012u, 2163315352u, 1179755238u, 3814033808u, 3062436439u, 4130396332u,
    4008507300u, 3193172601u, 3707663550u, 2674783966u, 2908674916u, 87958969u,
    505675807u, 1798889749u, 682289930u, 765178572u,
};
inline void snare9Block(State& v, i32* out) {
    const u32 start=v.next;
    v.next+=32;
    const i32 wires=v.snap.scale(v.bite)-v.extra;
    if (v.repeat) --v.repeat;
    else v.snap.step();
    if (wires>0 && start<sizeof(wires9)/sizeof(wires9[0])*128) {
        if (!(start&127)) v.seed=wires9[start>>7];
        i32 a=v.filter.band, b=v.filter.low;
        const i32 gain=start<128 ? wires*(i32(start)+27)/144 : wires;
        for (u32 i=0; i<32; ++i) {
            const i32 n=v.noise();
            const i32 z=n+frac(a,22446)-frac(b,17858);
            const i32 hit=z+frac(a,9765)-frac(b,1311);
            b=a; a=z;
            out[i]=frac(v.high(hit,5702),gain);
        }
        v.filter.band=a;
        v.filter.low=b;
    } else {
        for (u32 i=0; i<32; ++i) out[i]=0;
    }
    if (start>=64) {
        i32 level=v.amp.level;
        v.amp.step();
        const i32 step=(v.amp.level-level)>>5;
        const u32 first=start==64 ? 24 : 0;
        i32 attack=v.body;
        for (u32 i=first; i<32; ++i) {
            const i32 a=interpolate(shell9,v.phase[0]);
            const i32 b=interpolate(skin9,v.phase[1]);
            v.phase[0]+=v.delta[0]+v.sweep.scale(v.delta[2]);
            v.phase[1]+=v.delta[1]+v.sweep.scale(v.delta[3]);
            v.sweep.step();
            v.phase[2]=1664525u*v.phase[2]+1013904223u;
            v.mix+=frac((i32(v.phase[2])>>16)-v.mix,4325);
            v.colour+=frac(v.mix-v.colour,4260);
            const i32 texture=frac(v.colour,v.bend);
            const i32 drum=a+v.tail.scale(b)+texture;
            i32 hit=opxy::q31::multiply(level,drum);
            if (attack<32767) {
                hit=frac(hit,attack);
                attack+=1260;
            }
            out[i]+=hit;
            level+=step;
        }
        v.body=attack;
        v.tail.step();
    }
    for (u32 i=0; i<32; ++i) {
        const i32 x=out[i];
        out[i]=(x>32767 ? 32767 : x< -32767 ? -32767 : x)*256;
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
