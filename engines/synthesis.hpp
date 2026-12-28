#pragma once
#include "waves.hpp"
#include <opxy/q15.hpp>

// Fixed-point percussion building blocks. All arithmetic is per voice.
// Phase is a wrapping uint32 cycle at 44100 Hz. Audio stays in Q15 until
// the output shaper expands it to the kit's Q23 bus.
namespace txkit { namespace synth {

inline i32 interpolate(const i16* table, u32 phase) {
    const u32 i = phase >> 24;
    const i32 a = table[i];
    return a + ((table[i+1] - a) * i32((phase >> 12) & 4095) >> 12);
}
// The packed tables store the exact first difference, including wrap.
inline i32 interpolate(const i32* table, u32 phase) {
    const i32 cell = table[phase >> 24];
    // A paired multiply reads the slope directly in the upper half.
    // Three trailing zeros keep the same 12 fractional bits as before.
    const i16 blend=i16((phase>>9)&32760);
    return i16(cell)+opxy::q15::high(opxy::q15::multiply_pair(cell,blend));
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

inline i32 snareOutput(i32 x) {
    // The lower bound is symmetric even though Q15 admits -32768.
    return opxy::q15::saturate(x < -32767 ? -32767 : x)*256;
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
// Each head follows the same sweep. A short loop per head keeps the
// envelope, phase and wavetable address live throughout the pass.
template<bool top>
__attribute__((noinline)) inline void snareHead(State& v, i32* drum, u32 first) {
    const u32 j=top ? 1 : 0;
    u32 phase=v.phase[j];
    const u32 delta=v.delta[j];
    const i32 rise=v.delta[j+2];
    Env sweep=v.sweep;
    const Env tail=v.tail;
    for (u32 i=first; i<32; ++i) {
        if (top) drum[i]+=tail.scale(interpolate(skin9,phase));
        else drum[i]=interpolate(shell9,phase);
        phase+=delta+sweep.scale(rise);
        sweep.step();
    }
    v.phase[j]=phase;
    if (top) v.sweep=sweep;
}

__attribute__((noinline)) inline void snare9Block(State& v, i32* out) {
    const u32 start=v.next;
    v.next+=32;
    const i32 wires=v.snap.scale(v.bite)-v.extra;
    if (v.repeat) --v.repeat;
    else v.snap.step();
    if (wires>0 && start<sizeof(wires9)/sizeof(wires9[0])*128) {
        if (!(start&127)) v.seed=wires9[start>>7];
        i32 a=v.filter.band, b=v.filter.low, hp=v.hp;
        u32 seed=v.seed;
        const i32 gain=start<128 ? wires*(i32(start)+27)/144 : wires;
        for (u32 i=0; i<32; ++i) {
            seed=seed*1664525u+1013904223u;
            const i32 n=i32(seed)>>16;
            const i32 z=n+frac(a,22446)-frac(b,17858);
            const i32 hit=z+frac(a,9765)-frac(b,1311);
            b=a; a=z;
            hp+=frac(hit-hp,5702);
            out[i]=frac(hit-hp,gain);
        }
        v.hp=hp;
        v.seed=seed;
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
        i32 drum[32];
        snareHead<false>(v,drum,first);
        snareHead<true>(v,drum,first);
        u32 seed=v.phase[2];
        i32 mix=v.mix, colour=v.colour;
        const i32 depth=v.bend;
        for (u32 i=first; i<32; ++i) {
            seed=1664525u*seed+1013904223u;
            mix+=frac((i32(seed)>>16)-mix,4325);
            colour+=frac(mix-colour,4260);
            drum[i]+=frac(colour,depth);
        }
        v.phase[2]=seed;
        v.mix=mix; v.colour=colour;
        u32 i=0;
        for (; i<first; ++i) out[i]=snareOutput(out[i]);
        for (; i<32 && v.body<32767; ++i) {
            const i32 hit=opxy::q31::multiply(level,drum[i]);
            out[i]=snareOutput(out[i]+frac(hit,v.body));
            v.body+=1260;
            level+=step;
        }
        for (; i<32; ++i) {
            out[i]=snareOutput(out[i]+opxy::q31::multiply(level,drum[i]));
            level+=step;
        }
        v.tail.step();
    } else {
        for (u32 i=0; i<32; ++i) out[i]=snareOutput(out[i]);
    }
}

// The larger head sets the pitch. The octave mode rings for less
// time, with a weaker quadrature component at the dark end of TONE.
inline void snare8(State& v, const u32* p) {
    v.reset(p[0]);
    const i32 x=i32(p[0])-64, d=p[1], s=p[2], t=p[3];
    const i32 low=x<0 ? -x : 0;
    const i32 high=x>0 ? x : 0;
    v.delta[0]=(v.pitch*499)>>1;
    v.delta[1]=v.pitch*499;
    const i32 angle=-161*64-17*x-x*x/8-7*x*x*x/4096-(15*64-8*x)*t/127;
    const i32 tap=95*64-71*x-19*x*x/64-11*x*x*x/4096-(high*high*high*high>>13);
    v.phase[0]=0x40000000u+u32(angle)*186414u;
    v.phase[1]=0x40000000u+u32(tap)*186414u;
    const i32 ratio=tuning[127-t];
    const i32 body=16205+x*244+x*x*15/8+x*x*x/110;
    v.body=((body-(high*high*high/48))*(ratio>>3))/24086;
    v.mix=(20454-253*x*x/(64+low*93/64))*t/127;
    v.bite=(1873-x*17)*(127-t)*(127-t)/16129;
    v.extra=(15770+89*x+x*x/4)*(ratio>>3)/24086;
    v.amp.level=v.snap.level=v.tail.level=0x7fffffff;
    v.amp.rate=0x7fffffff-(v.pitch*224/10);
    v.snap.rate=0x7fffffff-v.pitch*71;
    // Wire lifetime is logarithmic and independent of the pitched part.
    const i32 stretch=tuning[d]>>4;
    const i32 duration=stretch*stretch/61000;
    // Softer hits lose the wire sustain slightly earlier.
    const i32 release=duration-(s<64 ? duration*(64-s)/420 : 0);
    v.tail.rate=0x7fffffff-0x7fffffff/release;
    v.repeat=duration*234/607;
    v.delta[2]=duration*113/607;
    v.delta[3]=duration*13/607;
    v.colour=s<3 ? 0 : 74*s*(s-2)/(s+7);
    v.next=0;
}
// Independent pseudorandom wire bursts selected by spectral fit from
// PCG64 seed 885025. The wire resonator runs across burst boundaries.
constexpr u32 wires8[] = {
    489665895u, 2174117175u, 653383881u, 3044791730u, 2022126877u, 564195280u,
    719550336u, 3606905757u, 3068276902u, 3615457209u, 3399943364u, 2219219716u,
    2524912903u, 4027945466u, 627156008u, 789702987u, 3362633303u, 2864489319u,
    610255714u, 2417394404u, 1818906589u, 1157427795u, 80357563u, 816122660u,
    949832685u, 1982951319u, 3288173512u, 3945574835u, 3267994910u, 1693123730u,
    648984473u, 3951589278u, 3983665861u, 923185810u, 219441590u, 2583717034u,
    546011450u, 1359019709u, 1310311127u, 52077430u, 665685268u, 1982609553u,
    547231268u, 1406529254u, 2390673846u, 2428673549u, 2653991037u, 1362084570u,
    873853788u, 2171410696u, 3675189591u, 3759167930u, 2809748064u, 3265664754u,
    2618021048u, 2367685021u, 4061906350u, 2196056397u, 2797909194u, 1681156329u,
    3559570857u, 1646361928u, 2048245803u, 2573027422u, 830335681u, 269778494u,
    438398802u, 2012827774u, 1761032178u, 3367681094u, 3191894097u, 2504289647u,
    448054310u, 2785330121u, 3582912617u, 1932040580u, 952995407u, 3952405838u,
    896538166u, 63078525u, 1563317603u, 4245162090u, 3977184568u, 1563226957u,
    1550353986u, 949090753u, 3494739324u, 2353064810u, 2199465775u, 757654303u,
    4202657234u, 947821454u, 262897199u, 3798959391u, 3986851209u, 2605797206u,
    3631681770u, 3021431312u, 1379923394u, 1820734602u, 521659091u, 3291353089u,
    3910217156u, 216077605u, 2035847756u, 1410563401u, 3144026357u, 1497876794u,
    1897614755u, 4203614962u, 697307044u, 2838140549u, 1912616546u, 1379002705u,
    232122411u, 1324205653u, 925982211u, 28194231u, 1998161931u, 1356074216u,
    2520220388u, 2529413429u, 2942946645u, 3521584950u, 4179089668u, 690461581u,
    4018333472u, 4180923430u, 2143663721u, 916538084u, 4247881902u, 1291189437u,
    1553015011u, 2515421539u, 680371573u, 450798356u, 3460646650u, 2673680851u,
    3575442342u, 3786503962u, 4022879392u, 626817072u, 2855631147u, 981186373u,
    1687753293u, 493828917u, 1109392506u, 185805770u, 909123334u, 3772315990u,
    2199414525u, 2662177087u, 2991762228u, 3591358667u, 411393865u, 764476676u,
    21552803u, 634569535u, 2350655201u, 2763359724u, 3765117770u, 377324224u,
    3892779724u, 270914909u, 3224821141u, 2265728455u, 4231782476u, 670823262u,
    2297388137u, 2843139628u, 3868060033u, 1529689558u, 109938068u, 2344271029u,
    4090177686u, 2581930434u, 692879168u, 1684951224u, 3760905467u, 2657283432u,
    2360320679u, 4174451092u, 2802110077u, 3001396075u, 3704011216u, 546383286u,
    3221659153u, 4163319765u, 1861431971u, 1113120770u, 3545319633u, 3447064956u,
};
__attribute__((noinline)) inline void snare8Block(State& v, i32* out) {
    const u32 start=v.next;
    v.next+=32;
    u32 a=v.phase[0], b=v.phase[1];
    const u32 da=v.delta[0], db=v.delta[1];
    Env amp=v.amp, snap=v.snap;
    const i32 body=v.body, mix=v.mix, bite=v.bite;
    for (u32 i=0; i<32; ++i) {
        out[i]=amp.scale((wave(a)*body)>>15);
        a+=da;
        amp.step();
    }
    for (u32 i=0; i<32; ++i) {
        const i32* pair=quadrature+2*(b>>24);
        const u32 delta=opxy::q15::multiply_pair(pair[1],i16((b>>9)&32760));
        const u32 xy=opxy::q15::add_pair(pair[0],delta);
        const i32 ring=(opxy::q15::low(xy)*mix-opxy::q15::high(xy)*bite)>>15;
        out[i]+=snap.scale(ring);
        b+=db;
        snap.step();
    }
    v.phase[0]=a; v.phase[1]=b;
    v.amp=amp; v.snap=snap;
    if (start<64) {
        const i32 edge=v.extra*45/100;
        const i32 slope=v.extra/50;
        i32 contact=v.extra/3-i32(start)*slope;
        for (u32 i=0; i<32 && start+i<44; ++i) {
            out[i]+=contact;
            contact-=slope;
        }
        if (!start) out[0]=out[1]-edge;
        else out[12]+=edge;
    }
    if (v.colour && start<sizeof(wires8)/sizeof(wires8[0])*128 && v.tail.level>120000) {
        if (!(start&127)) v.seed=wires8[start>>7];
        i32 older=v.filter.low, prev=v.filter.band, hp=v.hp;
        const u32 ramp=v.delta[2];
        const i32 gain=start+16+v.delta[3]<ramp
                      ? v.colour*(start+16+v.delta[3])/ramp : v.colour;
        i32 noise[32];
        u32 seed=v.seed;
        for (u32 i=0; i<32; ++i) {
            seed=seed*1664525u+1013904223u;
            const i32 x=(i32(seed)>>16)+prev+frac(prev,15945)-frac(older,19412);
            const i32 y=x-frac(prev,17695)-frac(older,13631);
            older=prev; prev=x;
            const i32 wire=y-hp;
            hp+=frac(wire,16890);
            noise[i]=frac(wire,gain);
        }
        v.seed=seed;
        Env tail=v.tail;
        u32 i=0;
        for (; i<32 && start+i<v.repeat; ++i) out[i]=snareOutput(out[i]+tail.scale(noise[i]));
        for (; i<32; ++i) {
            out[i]=snareOutput(out[i]+tail.scale(noise[i]));
            tail.step();
        }
        v.tail=tail;
        v.filter.low=older; v.filter.band=prev; v.hp=hp;
    } else {
        for (u32 i=0; i<32; ++i) out[i]=snareOutput(out[i]);
    }
}
} }
