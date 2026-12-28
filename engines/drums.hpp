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

// The head relaxes as the hit decays. The congas lose their bend more
// quickly than the toms. A short attack rounds the leading edge.
inline void tom8(State& s, const u32* p) {
    s.reset(p[0]);
    constexpr i32 roots[] = {1456, 2256, 3060, 3226, 4648, 6804}; // 1/16 Hz
    constexpr i32 length[] = {160, 147, 140, 161, 140, 140};
    constexpr i32 levels[] = {23000, 23100, 27900, 24100, 16800, 24700};
    const u32 t = p[5];
    const bool conga = t >= 3;
    const i32 x = i32(p[0])-64, d = i32(p[1])-64;
    const i32 drive = i32(p[3])-64, tune = i32(p[4])-64;
    const i32 shift = (t==4 ? drive*tune/40 : 0) + 28*tune + tune*(tune*9+drive*6+(tune>0 ? tune/2+drive*4 : -drive))/128 + drive*12;
    const i32 pitch = s.pitch + ((s.pitch*shift) >> 14);
    s.delta[0] = pitch*roots[t] >> 4;
    i32 stretch = d*33/32;
    if (d < 0) {
        stretch = d*(256+d)/640;
        if (conga) stretch = t==4 ? d*71/(71-d) : d*84/(42-d);
    }
    const i32 time = length[t] + stretch - (x*5+8)/16;
    const i32 energy = (128+x*13/8+x*x/(x<0 ? 128 : 84))*(256+tune+tune*tune/192) >> 8;
    const i32 force = (levels[t]*(128+drive*(conga ? 4 : 5)/5) >> 7)*energy >> 7;
    const i32 hot = force>32000 ? (force-32000) >> 10 : 0;
    const i32 decay = time - (d>0 ? d*hot/700 : 0);
    const i32 glide = decay - (conga ? (hot>0 && d<50 ? 18 : 26) : 8);
    const i32 noise = i32(p[2])*i32(p[2]);
    const i32 drop = (d > 24 && hot>5 ? (d-24)*(hot-5)*6 : 0);
    const i32 loss = t == 4 ? drop*2 : conga ? drop : drop/4;
    const i32 cap = 32200 - (loss > 12200 ? 12200 : loss);
    const i32 amplitude = force < cap ? force : cap;
    s.body = conga ? amplitude : amplitude*(40960-noise) / 36864;
    if (s.body > 32000) s.body = 32000;
    const i32 pressure = (conga ? (t==4 ? 16600 : 24100) : 23500);
    const i32 ratio = (force << 8)/pressure;
    const i32 intensity = ratio > 352 ? (t == 4 ? (ratio > 455 ? 455 : ratio) : 352) : ratio;
    const i32 depth = conga ? (t==3 ? 29 : 26) - loss/2400 : 64;
    const i32 range = conga ? intensity : (136+intensity*3/8);
    s.bend = (i32(s.delta[0]) >> 14) * (i32(p[3])*depth*range >> 8);
    s.colour = s.bend/(i32(s.delta[0]) >> 12);
    s.extra = !conga; // toms have a separate noise path
    if (conga) {
        s.amp.set(decay > 240 ? 240 : decay);
        s.sweep.set(glide > 240 ? 240 : glide);
        s.bite = noise >> 9;
        s.snap.set(64);
    } else {
        // Shape the initial strike separately from the low rumble.
        constexpr u32 seeds[] = {1318686620,182642322,9418471};
        s.seed = seeds[t];
        s.bite = noise*(t==0 ? 45 : t==1 ? 28 : 40) >> 6;
        s.mix = t==0 ? 520 : t==1 ? 552 : 1380;
        s.delta[2] = t==0 ? 540 : t==1 ? 960 : 840;
        s.delta[3] = t==2 ? 10 : 0;
        s.next=0;
        s.body = s.body*(x < -32 ? 256+x/2+16 : 256) >> 8;
        if (force>40000 && d>32) s.bend -= s.bend/8;
        const i32 tilt = t==0 ? 256+18*x/64 :
                         t==1 ? 256+(18*x+6*drive-4*tune)/64 :
                                268+(41*x-15*d)/64;
        const i32 amount = (s.body*tilt)>>8;
        s.body = amount > 32000 ? 32000 : amount;
        const i32 bodyTime = decay-(t==2 ? 1 : 0);
        s.amp.set(bodyTime > 240 ? 240 : bodyTime);
        const i32 bendTime = glide + (t==0 ? 6 : t==1 ? 3 : 0);
        s.sweep.set(bendTime>240 ? 240 : bendTime);
        s.snap.set(t==0 ? 173 : t==1 ? 167 : 169);
        s.bend = (s.bend>>8)*(t==1 ? 262 : 256);
        s.colour = s.colour*(t==2 ? 294 : t==1 ? 335 : 180)>>8;
        const i32 detune = (i32(s.delta[0])>>11)*(t==2 ? -8 : t==1 ? 8 : 0);
        s.delta[0]+=detune;
    }
    s.phase[0] = 0x40000000u - s.delta[0]*(t==0 || t==3 ? 6 : 4);
    s.tail.level = 0x7fffffff;
    s.tail.rate = (t==0 || t==3) ? 1860000000 : 1680000000;
}
template<bool tom>
inline void tom8Loop(State& s, i32* out) {
    for (u32 i=0; i<32; ++i) {
        const i32 a = s.sin(0, s.sweep.scale(s.bend));
        const i32 third = 3*a - 4*frac(frac(a,a),a);
        const i32 drum = a + s.sweep.scale(frac(third,s.colour));
        const i32 grains = s.smooth(s.noise(),1250);
        i32 hiss = grains;
        if (tom) {
            s.hp += frac(grains-s.hp,s.delta[2]);
            s.filter.low += frac(s.hp-s.filter.low,s.mix);
            hiss = s.hp - s.filter.low;
            if (s.next<1250) {
                hiss += ((grains - s.hp)*i32(s.delta[3])*(1250-i32(s.next)))>>17;
                ++s.next;
            }
        }
        const i32 n = tom ? (s.snap.scale(hiss*s.bite) >> 7) : s.snap.scale(frac(hiss,s.bite))*256;
        const i32 level = s.amp.scale(s.body);
        const i32 v = ((drum*level) >> 7) + n;
        out[i] = v - s.tail.scale(v);
        s.amp.step(); s.sweep.step(); s.snap.step(); s.tail.step();
    }
}

inline void tom8Block(State& s, i32* out) {
    if (s.extra) tom8Loop<true>(s,out);
    else tom8Loop<false>(s,out);
}

// Coupled modes of the upper and lower heads share a fast and slow
// tension release. A third, higher mode dies away after the strike.
inline void head9(State& s, const u32* p) {
    s.reset(p[0]);
    const u32 t = p[4];
    const i32 pitch = 97392 + (i32(p[0])-64)*507;
    const i32 root = t==0 ? 1465 : t==1 ? 1792 : 2149;
    s.delta[0] = (pitch*root >> 4);
    s.delta[1] = (s.delta[0] >> 10)*(t==2 ? 698 : 685);
    const i32 depth = (i32(p[3])*9 - i32(p[3]*p[3])/52);
    s.bend = ((97392*root)>>13)*depth/3;
    s.sweep.set(21);
    s.tail.set(84);
    s.snap.set(126);
    const i32 d = i32(p[1])-64;
    const i32 length = t==0 ? 24100+d*(d<0 ? 150 : 115) : 16400+d*(d<0 ? 94 : 80);
    s.amp.level = 0x7fffffff;
    s.amp.rate = 0x7fffffff / (length>>5);
    s.body = 0;
    s.bite = i32(p[2])*10;
    s.colour = i32(s.delta[0])>>12;
    s.next = 0;
    s.mix = 0;
    s.delta[2] = (s.delta[0]>>10)*(t==2 ? 1877 : 1830);
}
inline void head9Block(State& s, i32* out) {
    if (!s.next) {
        for (u32 i=0;i<32;++i) out[i]=0;
        s.next=1;
        return;
    }
    // Advance the pitch envelopes at the 32-sample block rate.
    const i32 bend = s.sweep.scale(s.bend) + (s.tail.scale(s.bend)*3>>3);
    s.sweep.step();
    s.tail.step();
    // Interpolate the cubic decay and short attack over each block.
    s.amp.level = s.amp.level>s.amp.rate ? s.amp.level-s.amp.rate : 0;
    s.mix += frac(0x7fffffff-s.mix,7260);
    const i32 end = s.amp.scale(s.amp.scale(s.amp.scale(s.mix)));
    const i32 step = (end-s.body)>>5;
    i32 gain = s.body;
    s.body = end;
    // Render the two heads first so their increments and phases fit
    // in registers. Reuse the output block for the intermediate sum.
    const u32 da = s.delta[0] + bend;
    const u32 db = s.delta[1] + (bend>>8)*170;
    const u32 dc = s.delta[2] + (bend>>3)*15;
    u32 a = s.phase[0], b = s.phase[1];
    for (u32 i=0;i<32;++i) {
        a += da;
        b += db;
        out[i] = interpolate(membrane,a) + (interpolate(membrane,b)>>1);
    }
    s.phase[0] = a;
    s.phase[1] = b;
    for (u32 i=0;i<32;++i) {
        s.phase[2] += dc;
        const i32 n = s.noise();
        const i32 air = s.filter.pass(n,s.colour,22000);
        const i32 tap = (wave(s.phase[2])*9>>4) + frac(n,s.bite) + (air>>3) + (s.filter.low>>1);
        const i32 voice = out[i] + s.snap.scale(tap);
        out[i] = shape(opxy::q31::multiply(voice,gain));
        gain += step;
        s.snap.step();
    }
}

// A short higher mode couples to the shell. The instant of release
// determines both its displacement and velocity, so attack length
// also affects the level and phase of the ringing part.
inline void bass8(State& s, const u32* p) {
    s.reset(p[0]);
    const i32 pitch = s.pitch;
    const i32 x = (pitch*43) >> 12; // pitch ratio in Q10
    const i32 x2 = (x*x) >> 10;
    const i32 strike = 60 + (p[2]*11 >> 2);
    s.next = strike;
    const i32 high = 121*pitch + 553000 + x2*422;
    s.delta[0] = high - (x>1024 ? (x-1024)*738 : 0);

    // Unsigned phase arithmetic wraps at one cycle.
    const u32 phase = u32(strike-18)*u32(high) + 87500000u
                    - (x>1024 ? u32((x-1024)*(40000+738*strike)) : 0)
                    + u32(x*(178000000/(1000+strike*10+strike*strike/20+strike*strike*strike/6000)));
    s.phase[0] = phase - (s.next+1)*s.delta[0] + 0x40000000u;
    const i32 rotation = -318000000 + x*204000 + strike*(554000 - 550*x);
    const u32 angle = phase + u32(rotation) + (strike > 324 && x>1400 ? (strike-324)*(x-1400)*1320u : 0u);
    const i32 c = wave(angle+0x40000000u), q = wave(angle);
    const i32 stiffness = 62*x - 10400 - (x2*174 >> 3);
    const i32 speed = -4800 + 22*x - (x2*57 >> 3);
    s.body = (stiffness*c >> 15) - 370 - x + strike;
    s.bite = ((speed+1500)*q >> 15) - 1680 + (x>>1) - 16*strike - (c>>3);
    const i32 initial = pitch*39 >> 7;
    s.mix = initial < 32600 ? initial : 32600;
    const i32 d = i32(p[1]);
    const i32 time = (d < 16 ? 110+d*25/16 : d < 32 ? 120+d*15/16 :
                      d < 64 ? 130+d*41/64 : 139+d/2)
                   - (i32(p[0])-64)*19/64 + (x<1024 ? (x-1024)/350 : 0)
                   - (d<10 ? (10-d)/3 : 0);
    s.amp.set(time-(d>96 && x<860 ? (d-96)/14 : 0));
    s.snap.set(127);
    s.extra = d<15 ? (15-d)*12 : 0;
    if (d<12) {
        const i32 attenuation = x<1200 ? 256 : 256 - (12-d)*(x-1200)/50;
        s.body = s.body*attenuation >> 8;
        s.bite = s.bite*attenuation >> 8;
    }
    if (strike>320 && x>1400) {
        const i32 strength = 256 + (strike-320)*(x-1750)/360;
        s.body = s.body*strength >> 8;
        s.bite = s.bite*strength >> 8;
    }
    // Strong shell vibration excites a second harmonic.
    const i32 power = ((s.body>>2)*(s.body>>2) + (s.bite>>2)*(s.bite>>2)) >> 16;
    s.delta[2] = (d>70 ? d-70 : 0)*power/12;
    s.sweep.set(time-10-(d>96 ? (d-96)*(x-1000)/6500 : 0));
    s.delta[1] = pitch*49 + pitch/4;
    s.bend = (pitch>>4)*(i32(p[4])*5/4);
    // A weak strike barely stretches the head.
    if (power<100) {
        s.bend = (s.bend>>7)*(28+power);
        s.body = s.body*(412+power)>>9;
        s.bite = s.bite*(412+power)>>9;
    }
    s.colour = 1700 + i32(p[3])*690/(131-i32(p[3]));
    if (s.colour>26000) s.colour=26000;
}
inline void bass8Block(State& s, i32* out) {
    for (u32 i=0; i<32; ++i) {
        i32 value;
        if (s.next) {
            --s.next;
            value = frac(s.sin(0),s.mix);
        } else {
            s.phase[1] += s.delta[1] + s.sweep.scale(s.bend);
            const i32 a = wave(s.phase[1]+0x40000000u);
            const i32 b = wave(s.phase[1]);
            const i32 shell = (a*s.body >> 15) - (b*s.bite >> 15);
            const i32 harmonic = frac(frac(a,b),s.delta[2]);
            value = s.amp.scale(shell + s.amp.scale(harmonic)) + s.snap.scale(s.extra);
            s.snap.step();
            s.amp.step();
            s.sweep.step();
        }
        const i32 limited = value>31500 ? 31500 : value < -31500 ? -31500 : value;
        out[i] = s.smooth(limited*256,s.colour);
    }
}

} // synth

namespace tx8bd {
using synth::State;
using synth::idle;
inline void trigger(State& s, const u32* p) { synth::bass8(s,p); }
inline void render(State& s, i32* out) { synth::bass8Block(s,out); }
}
namespace tx9bd {
using synth::State;
using synth::idle;
inline void trigger(State& s, const u32* p) { synth::kick9(s,p); }
inline void render(State& s, i32* out) { synth::kick9Block(s,out); }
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
