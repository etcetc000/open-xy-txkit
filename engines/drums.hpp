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

// Two detuned pulse trains excite one damped resonator. Opposite edges
// have different weights. Split each edge over adjacent samples to avoid
// stepping the strike time by an entire sample at high pitches.
inline void bell(State& v, const u32* p) {
    v.reset(p[0]);
    const i32 d = p[1], k = p[2], r = p[3], x = i32(p[0])-64;
    v.delta[0] = 540*v.pitch + (v.pitch*1107>>11);
    const i32 upper = 12800 + ((k*(41521 + k*(1052 + k*6/5)/16)+512)>>10);
    v.delta[1] = upper*(v.pitch>>4)+(upper*(v.pitch&15)>>4);
    for (u32 i=0; i<2; ++i) {
        v.delta[i+2] = 0x3fffffffu/(v.delta[i]>>14);
        v.phase[i] = 32*v.delta[i];
    }
    // DROP shortens the loud strike relative to the two slower decays.
    const i32 stretch = (tuning[r]>>5)+1520;
    const i32 time = ((tuning[d]>>4)*(tuning[d]>>4)>>10);
    const i32 warp = 1075-d*5/4-x/3-(x>0 ? x/2 : 0);
    const i32 duration = (((time>>2)*stretch)/760*warp)>>10;
    const i32 gain = 40632-170*d-(d*d>>1);
    const i32 damp = (d<64 ? 64-d : 0)*(r<48 ? 48-r : 0);
    const i32 dry = 32768*128/(128+r*4/3+r*r/45);
    const i32 ring = (gain*dry)>>15;
    const i32 tail = ring<6000 ? ring*3/4 : 4588;
    v.body = 0;
    v.bite = (ring-tail)*(9200-d*13-damp/2);
    v.extra = tail*(9550-d*22-damp/3);
    v.mix = gain*(26900+d*72+r*23+(x>0 ? x*(d-60) : 0));
    v.amp.level = v.snap.level = v.tail.level = 0x7fffffff;
    const i32 attack = (time*450)/36180;
    const i32 decay = (duration*5100)/36180;
    const i32 sustain = (duration*1330)/3618;
    v.snap.rate = 0x7fffffff-(0x7fffffff/(attack+16))*32;
    v.amp.rate = 0x7fffffff-(0x7fffffff/(decay+16))*32;
    v.tail.rate = 0x7fffffff-(0x7fffffff/(sustain+16))*32;
    v.colour = x>0 ? (x*x*3/2) : 0;
    v.next = 0;
    v.hp = v.lp = v.bend = v.pitch = 0;
    // Cancel the DC component of the two unipolar pulse trains.
    v.repeat = ((v.delta[0]+v.delta[1])>>11)*22/32;
    v.filter.low = 100000;
}
inline void bellBlock(State& v, i32* out) {
    if (!v.next) {
        for (u32 i=0; i<32; ++i) out[i]=0;
        v.next=1;
        return;
    }
    const i32 slow = v.amp.scale(v.bite)+v.tail.scale(v.extra)-1208000;
    const i32 total = v.snap.scale(v.mix)+(slow>0 ? slow : 0);
    v.snap.step(); v.amp.step(); v.tail.step();
    const i32 target = total-frac(total,v.colour);
    i32 gain = v.body ? v.body : target;
    const i32 step = (target-gain)>>5;
    v.body = target;
    i32 band=v.filter.band, low=v.filter.low, direct=v.hp;
    // Carry the unused part of each edge across block boundaries.
    i32 db=v.lp, dl=v.bend, dd=v.pitch;
    for (u32 i=0; i<32; ++i) {
        low += frac(band,3955);
        band -= frac(low,3955)+frac(band,717);
        direct=frac(direct,11469)+dd;
        band+=db; low+=dl;
        db=dl=dd=0;
        for (u32 j=0; j<2; ++j) {
            v.phase[j]+=v.delta[j];
            const u32 a = v.phase[j]&0x7fffffffu;
            if (a<v.delta[j]) {
                const i32 u = ((a>>14)*v.delta[j+2])>>15;
                const bool half = i32(v.phase[j])<0;
                const i32 b = half ? -92800 : 243600;
                const i32 l = half ? 74800 : 87600;
                const i32 h = half ? 81800 : -109000;
                const i32 y = frac(b,u), z=frac(l,u), w=frac(h,u);
                band+=y; low+=z; direct+=w;
                db+=b-y; dl+=l-z; dd+=h-w;
            }
        }
        out[i]=shape(opxy::q31::multiply(band+direct+i32(v.repeat),gain)*9>>6);
        gain+=step;
    }
    v.filter.band=band; v.filter.low=low; v.hp=direct;
    v.lp=db; v.bend=dl; v.pitch=dd;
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
    i32 strike[32];
    i32 hp=v.hp, lp=v.lp;
    const i32 colour=v.colour, mix=v.mix, body=v.body;
    const i32 removeLow=body ? -1 : 0;
    Filter filter=v.filter;
    for (u32 i=0; i<32; ++i) {
        const i32 raw=opxy::q15::product(3-out[i],14400);
        // One pole removes the square fundamentals. The second difference
        // emphasizes the stick impact while the lower band rings on.
        hp+=frac(raw-hp,colour);
        const i32 bright=raw-hp;
        lp+=frac(bright-lp,18700);
        const i32 upper=bright-lp;
        const i32 ring=filter.pass(bright-(lp & removeLow),31387,6333);
        out[i]=((bright+frac(-lp,mix))>>1)+frac(ring,mix)*3;
        strike[i]=upper;
    }
    v.hp=hp; v.lp=lp;
    v.filter=filter;
    Env amp=v.amp, snap=v.snap;
    for (u32 i=0; i<32; ++i) {
        const i32 metal=amp.scale(out[i])+snap.scale(strike[i]);
        out[i]=shape(metal+((metal*body*3)>>2));
        amp.step(); snap.step();
    }
    v.amp=amp; v.snap=snap;
}
// Model the rim as a biased, driven pair of resonances. As the high
// mode dies away the lower one can only cross the threshold briefly.
// There is a sharp secondary tap on the falling edge of each pulse.
inline i32 limit64(i32 x) { return x<0 ? 0 : x>64 ? 64 : x; }
inline void rim8(State& s, const u32* p) {
    s.reset(p[0]);
    const i32 x=i32(p[0])-64, y=i32(p[1])-64, t=p[2];
    const i32 a=limit64(-y), b=limit64(x), c=limit64(-x), j=limit64(y);
    // Light contact at low pitch, short decay and high tone softens the tap.
    i32 light=limit64((a+c*46/64+t*26/64-83)*5/2);
    light=light*limit64(c*119/64)/64;
    light=light*limit64(t*4/5)/64;
    light=light*limit64(10*(64-a)+9)/64;
    light=light*limit64(2*c-13)/64;
    const i32 rim=1800*64+14*x+5*x*x/64+(b*b*b*b>>16);
    s.delta[0] = (s.pitch>>6)*rim+((s.pitch&63)*rim>>6);
    s.delta[1] = s.pitch*450+s.pitch*3*b/64;
    s.phase[0] = u32(-970670000+x*982600+x*x*7510)-s.delta[0];
    s.phase[1] = u32(454570000-x*10680700-x*x*60080)-s.delta[1];
    const i32 pitch=s.pitch;
    // Work in units of the high mode. Only advance these rising ratios
    // until the threshold has shut the excitation off completely.
    s.mix = (199230-2294*x+15*b*b)*(640-light)/640;
    s.bend = (19923-262*x+(x*x*23>>3)+49*b+147*j+66*a)*(320-light)/320;
    const i32 mtime=(162*64+6*b+5*a)*(512-light)/512;
    const i32 biasTime=(82*64+6*x+9*y)*(1024-light*9/4-a*c/64)/1024;
    s.delta[2] = (pitch*2153+50*mtime)/(100*mtime);
    s.delta[3] = (pitch*2153+50*biasTime)/(100*biasTime);
    const i32 drive=(320-2*c-3*b)*(640+a*6)/640;
    const i32 speed=(106+43*b/64)*(4096-22*c*a/64)/4096;
    const i32 decay=247+y*200/64-x*78*(64+y)/4096+33*a*a/4096
                   -12*light/64+10*c*a*a/262144+limit64(3*c-120)*a*t/47000+68*c*j/4096;
    const i32 rise=(40+x*34/64+x*x*16/4096+x*x*x*4/262144)*(112-light)/112;
    s.body=drive;
    s.amp.level=s.snap.level=s.sweep.level=s.tail.level=0x7fffffff;
    s.amp.rate=0x7fffffff-2147483647/(decay+1);
    s.snap.rate=0x7fffffff-pitch*22050u/(rise+1);
    s.sweep.rate=0x7fffffff-pitch*22050u/(speed+1);
    s.tail.rate=0x7fffffff-pitch*92;
    const i32 hz=575+(t*(398+t*89/64)>>7);
    const i32 w=(hz*467+50)/100;
    const i32 damp=(5900+(x*x*2/5)+(3280+61*c)*a*a/4096)*(640-light*3-c*j/42)/640;
    s.colour=w-(w*a*(64-light)>>15)+(w*a*limit64(64+x*2)>>15);
    s.extra=2*damp;
    s.hp=4260+a*92;
    const i32 scale=1595800000/tuning[p[1]];
    const i32 volume=(scale*(1024+3*x+y*y/64-2*y)>>10);
    const i32 trim=limit64(2*c-24);
    s.bite=volume*(640-84*a/64-2*light+5*c*j/128-a*b/64+trim*a/31+trim*a*t/6500)/640;
    const i32 width=(1556+x*x*13/100-6*y)*(640-3*a)/640;
    s.delta[4]=16777216/width;
    const i32 edge=(5243-22*x*x/100+23*a)*(640-9*light-2*c+a*c/32)/640;
    const i32 soft=limit64(c*3)*a/64;
    const i32 trimEdge=64-soft*(39-c/3)/64;
    s.delta[5]=edge>0 ? edge*trimEdge/64 : 0;
    s.next=600*97392/pitch;
}
inline void rim8Block(State& s, i32* out) {
    u32 i=0;
    for (; i<32 && s.next; ++i,--s.next) {
        if (s.bend>s.mix+1572864 || s.mix>15000000) { s.next=0; break; }
        const i32 carrier=s.sin(0)>>3;
        const i32 mod=(s.sin(1)*(s.mix>>8))>>15;
        const i32 x=carrier+mod+(s.bend>>8);
        const i32 k=s.sweep.scale(s.body*256);
        const i32 raw=x>16000 ? 0 : x< -16000 ? 4096 : 2048-((x*k)>>12);
        i32 pulse=raw<0 ? 0 : raw>4096 ? 4096 : raw;
        if (i32(s.phase[0]+0x40000000u)<0 && x> -5120 && x<3072) {
            const i32 offset=x+1024;
            const i32 fall=4096-((offset<0 ? -offset : offset)*i32(s.delta[4])>>12);
            if (fall>0) pulse+=s.tail.scale(fall*i32(s.delta[5])>>12);
        }
        s.mix+=frac(s.mix,s.delta[2]);
        s.bend+=frac(s.bend,s.delta[3]);
        s.snap.step();
        const i32 env=s.amp.scale(s.bite-s.snap.scale(s.bite));
        out[i]=-((pulse*env)>>8);
        s.amp.step(); s.sweep.step(); s.tail.step();
    }
    for (; i<32; ++i) out[i]=0;
    for (i=0; i<32; ++i) {
        const i32 band=s.filter.band;
        s.filter.low+=frac(band,s.colour);
        const i32 high=out[i]-s.filter.low-frac(band,s.extra);
        s.filter.band+=frac(high,s.colour);
        const i32 y=high+frac(band,s.hp);
        out[i]=y>262143 ? 8388607 : y< -262143 ? -8388607 : y*32;
    }
}

// Three modes decay into a shared clipper. The tone knob moves the
// high-pass resonance independently of the stick and drum pitches.
inline void rim9(State& s, const u32* p) {
    s.reset((p[0]+64)>>1);
    const i32 pitch = s.pitch + ((p[0]&1) ? s.pitch/184 : 0);
    const i32 x = i32(p[0])-64, d = i32(p[1])-64, t = i32(p[2]);
    s.delta[0] = pitch*218+pitch*3/10;
    s.delta[1] = pitch*489+pitch/5;
    s.delta[2] = pitch*1048;
    s.phase[0] = 848300000u-s.delta[0];
    s.phase[1] = 718400000u-s.delta[1];
    s.phase[2] = 220100000u-s.delta[2];
    s.amp.level = 286045000;
    s.snap.level = 508740000;
    s.tail.level = s.sweep.level = 0x7fffffff;
    s.amp.rate = 0x7fffffff-pitch*83/2;
    s.snap.rate = 0x7fffffff-pitch*100;
    s.sweep.rate = 0x7fffffff-pitch*238;
    const i32 duration = 975+d*9;
    s.tail.rate = 0x7fffffff-(pitch*4410/duration)*5;
    s.mix = 153800-d*207+(d*d>>1)+x*66+t*36;
    s.colour = 1052 + t*(955+t*5)/128;
    s.extra = 20700+t*9;
    s.bite = 13000+x*38-(t*t>>4);
}
inline void rim9Block(State& s, i32* out) {
    for (u32 i=0; i<32; ++i) {
        const i32 strike = s.amp.scale(s.sin(0))+s.snap.scale(s.sin(1))
                         + s.sweep.scale(s.sin(2));
        const i32 clip = strike>1749 ? 1749 : strike< -1749 ? -1749 : strike;
        out[i] = s.tail.scale((clip*s.mix)>>10);
        s.amp.step(); s.snap.step(); s.sweep.step(); s.tail.step();
    }
    for (u32 i=0; i<32; ++i) {
        s.filter.low+=frac(s.filter.band,s.colour);
        const i32 high=out[i]-s.filter.low-frac(s.filter.band,s.extra);
        s.filter.band+=frac(high,s.colour);
        const i32 y=s.smooth(high,s.bite);
        out[i]=y>524287 ? 8388607 : y< -524287 ? -8388607 : y*16;
    }
}

// Each tom has a reproducible rattle. Reselect the noise stream every
// 256 frames, keeping the filters continuous. These are independent
// PRNG seeds (PCG64 seed 523996) selected by spectral fit.
constexpr u32 rattleSeeds[3][96] = {
    {
        3069854604u, 3438923588u, 3593603018u, 3222618454u, 3480080952u, 3374480707u,
        2729637897u, 2579378791u, 2120418047u, 1318434580u, 0u, 549712092u,
        3415475842u, 864845272u, 29690934u, 0u, 0u, 3921883449u,
        1807594197u, 3642250942u, 3085836502u, 1485952651u, 3292220599u, 3574274851u,
        1972455597u, 2437985798u, 2955017148u, 524326936u, 0u, 0u,
        662059553u, 3688034936u, 1213175379u, 3104373042u, 3838287678u, 2567319343u,
        1586544807u, 4238993932u, 2773619780u, 1886600575u, 3432760458u, 0u,
        2047422929u, 3102482281u, 663894385u, 1892350128u, 4009835528u, 1816967011u,
        848911460u, 3359087650u, 0u, 4082667018u, 2407211575u, 3601694575u,
        3234416952u, 604025182u, 3082252031u, 3148620837u, 3551700794u, 0u,
        2069478777u, 2648067145u, 0u, 4098019140u, 1047776095u, 900680024u,
        2832383951u, 3181677543u, 1878078272u, 0u, 2214884046u, 0u,
        4216819791u, 59526750u, 3688892554u, 3827284522u, 3953543930u, 1892626329u,
        3011291762u, 0u, 1666598039u, 2941114955u, 2168954017u, 392234206u,
        2390613918u, 851576754u, 0u, 0u, 0u, 0u,
        1801495210u, 3272118703u, 0u, 3644383678u, 3109700616u, 1003452523u,
    },
    {
        2379189974u, 1346596406u, 2564483817u, 1659825092u, 611839657u, 3021774417u,
        545355907u, 3697941388u, 4183234213u, 4212776063u, 338497979u, 0u,
        4246776904u, 104283397u, 1093883654u, 2966188855u, 1493559650u, 4012244396u,
        342573757u, 2480704034u, 3104843356u, 733178900u, 3090211898u, 819324062u,
        1702153525u, 1607300820u, 87422907u, 2805293938u, 2445077580u, 66938997u,
        1869179494u, 762844813u, 385213128u, 3000407006u, 1814272594u, 1674886610u,
        1238728082u, 2809188577u, 2112469529u, 1868829237u, 1296176007u, 434268125u,
        2471091220u, 1691109759u, 679324654u, 3384789154u, 0u, 3240896880u,
        2117490076u, 3040105250u, 1192112566u, 0u, 1116750389u, 3853353269u,
        0u, 140493654u, 2861124965u, 1192052735u, 0u, 0u,
        0u, 3458184953u, 0u, 0u, 2224317214u, 2521367277u,
        444519659u, 1029626675u, 0u, 1279835493u, 1253562580u, 3657346885u,
        3405081462u, 3274306680u, 2457492317u, 4146769295u, 1317228309u, 3822849736u,
        992987035u, 645405499u, 4156658291u, 1805115598u, 1030528531u, 2343408373u,
        4189446619u, 3447334134u, 1561636739u, 2582821413u, 208312784u, 1543547964u,
        444697154u, 1631521832u, 114600918u, 2213694269u, 2696275551u, 2203530015u,
    },
    {
        2807473422u, 1972824962u, 2737584337u, 0u, 441368531u, 0u,
        0u, 551189606u, 3175494158u, 1627566340u, 3566640093u, 657544302u,
        0u, 3083194345u, 0u, 1190157462u, 362400657u, 2166833116u,
        1218426985u, 488264772u, 100063127u, 2469062930u, 3851687205u, 876939242u,
        4143639666u, 10700435u, 127616722u, 3415840992u, 1764996393u, 474472654u,
        3126502933u, 1848180324u, 1457145472u, 689464585u, 2418602487u, 2620516769u,
        2742130552u, 2402282682u, 3728455193u, 3417073382u, 3168700709u, 2963346858u,
        1403959737u, 3267829114u, 1558638263u, 1360928936u, 0u, 1058520645u,
        1885006208u, 1043294194u, 3014856489u, 298230915u, 3494757851u, 1783078516u,
        77139891u, 171198232u, 2718670118u, 708863576u, 0u, 915436557u,
        2144888829u, 305452792u, 2835842909u, 0u, 1153084280u, 777047421u,
        1906053078u, 0u, 2061957999u, 2765787792u, 851888586u, 935053266u,
        3051141365u, 0u, 2373900534u, 0u, 2588107679u, 4174216045u,
        3278910604u, 3580680804u, 2756330159u, 192742574u, 1813854129u, 1782854629u,
        3615057798u, 3254010604u, 2297285189u, 3843631705u, 2218785827u, 4222563396u,
        2599877491u, 2852154247u, 3611713981u, 2599057822u, 2867020812u, 0u,
    },
};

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
        s.phase[2] = t;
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
        const i32 heat = d>24 && drive>0 && tune>0 ? (d-24)*drive*tune/31000 : 0;
        const i32 damping = t==2 && x>0 && d<0 ? (x-d)/44 : 0;
        const i32 bodyTime = decay-(t==2 ? 1 : 0)-damping
                           + (t==2 ? heat/2 : t==1 ? -heat/4 : 0);
        if (t>0) s.body = s.body*(256-heat*5)>>8;
        s.amp.set(bodyTime > 240 ? 240 : bodyTime);
        const i32 bendTime = glide + (t==0 ? 6 : t==1 ? 3-heat : -heat);
        s.sweep.set(bendTime>240 ? 240 : bendTime);
        s.snap.set(t==0 ? 173 : t==1 ? 167 : 169);
        s.bend = (s.bend>>8)*(t==1 ? 262 : 256);
        s.colour = s.colour*(t==2 ? 294 : t==1 ? 335 : 180)>>8;
        const i32 detune = (i32(s.delta[0])>>11)*(t==2 ? -8-heat : t==1 ? 8-heat*2 : 0);
        s.delta[0]+=detune;
    }
    // A hard strike on a loosely tuned head can sustain the initial
    // tension before the pitch falls. Express the hold in 32-frame blocks.
    s.repeat = 0;
    if ((t==2 || t>=4) && tune < -14 && d>40 && force>30000) {
        const i32 tension = t==4 ? 37 : t==5 ? 53 : 82;
        const i32 excitation = force>35000 ? 50 : (force-30000)/100;
        const i32 width = (d-40)*(-tune-14)*excitation/(tension*50);
        const i32 hold = width>18 ? 18 : width;
        s.amp.set(decay + hold/5);
        s.sweep.set(glide + (conga ? hold+hold/6 : hold*3/4));
        s.bend = (s.bend>>8)*(256-hold*(t==2 ? 3 : 4));
        s.delta[0] -= (s.delta[0]>>11)*hold*3/4;
        s.repeat = hold*(t==2 ? 14 : 11);
        s.wait = hold*(t==5 ? 10 : 7);
        s.colour = s.colour*(256-hold*3)>>8;
    }
    // At high tension the top conga returns to pitch earlier. Fade the
    // correction in with drive and tuning so quieter strikes stay round.
    if (t==5 && d>24 && tune>0 && drive>0 && force>32000) {
        const i32 pressure=limit64((force-32000)/360);
        const i32 tension=limit64(2*tune)*limit64(2*drive)/64;
        const i32 trim=pressure*tension*limit64((d-24)*3)/4096;
        s.amp.set(decay-(trim*4+32)/64);
        s.sweep.set(glide-(trim*5+32)/64);
        s.bend=(s.bend>>8)*(256-trim*3/8);
        s.delta[0]+=(s.delta[0]>>11)*(trim/9);
        s.colour=s.colour*(256+trim/2)>>8;
    }
    if (t==4 && d>24 && tune>0 && force>24000) {
        const i32 heat = (force-24000)/500;
        const i32 damp = (heat<14 ? heat : 14)*(tune>36 ? 36 : tune)/96;
        const i32 amount = force>48000 ? (force>64000 ? 0 : damp*(64000-force)/16000) : damp;
        s.amp.set(decay-amount);
        s.sweep.set(glide+amount*2);
        s.body = s.body*(256-5*amount)>>8;
    }
    s.phase[0] = 0x40000000u - s.delta[0]*(t==0 || t==3 ? 6 : 4);
    s.tail.level = 0x7fffffff;
    s.tail.rate = (t==0 || t==3) ? 1860000000 : 1680000000;
}
template<bool tom>
inline void tom8Loop(State& s, i32* out) {
    u32 phase=s.phase[0];
    const u32 delta=s.delta[0];
    const i32 bend=s.bend, colour=s.colour, body=s.body;
    Env sweep=s.sweep, amp=s.amp;
    const bool decay=!s.wait, falling=!s.repeat;
    for (u32 i=0; i<32; ++i) {
        phase+=delta+sweep.scale(bend);
        const i32 a=wave(phase);
        const i32 third=3*a-4*frac(frac(a,a),a);
        const i32 drum=a+sweep.scale(frac(third,colour));
        out[i]=(drum*amp.scale(body))>>7;
        if (decay) amp.step();
        if (falling) sweep.step();
    }
    s.phase[0]=phase;
    s.sweep=sweep; s.amp=amp;
    Env snap=s.snap;
    const i32 bite=s.bite;
    for (u32 i=0; i<32; ++i) {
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
        out[i]+=tom ? (snap.scale(hiss*bite) >> 7) : snap.scale(frac(hiss,bite))*256;
        snap.step();
    }
    s.snap=snap;
    Env tail=s.tail;
    if (tail.level) {
        for (u32 i=0; i<32; ++i) {
            out[i]-=tail.scale(out[i]);
            tail.step();
        }
        s.tail=tail;
    }
}

inline void tom8Block(State& s, i32* out) {
    if (s.wait) --s.wait;
    if (s.repeat) --s.repeat;
    if (s.extra) {
        const u32 pos = s.phase[1];
        if (pos < 96*256 && !(pos & 255)) {
            const u32 seed = rattleSeeds[s.phase[2]][pos>>8];
            if (seed) s.seed = seed;
        }
        s.phase[1] = pos+32;
        tom8Loop<true>(s,out);
    }
    else tom8Loop<false>(s,out);
}

// Each head has two modes and a short, brighter strike mode. The pitch
// drops in two stages, first rapidly and then over the rest of the hit.
struct Head {
    i32 root, lower, strike; // nominal frequencies in sixteenths of a Hz
    i32 topDelay, lowerDelay, strikeDelay, tensionDelay;
    i32 fast, slow, depth, snap;
    i32 noise, cutoff, weight, rise;
    i32 impact, band, low, bias, edge;
};
constexpr Head heads[] = {
    {1465,975,2680, 72,77,82,92, 820,1080,765,127, 10,100,12700,1740, 124,15,25,3100,29400},
    {1791,1191,3220, 75,51,78,68, 820,865,758,122, 13,-260,12700,1660, 120,15,25,3820,37700},
    {2149,1463,3928, 78,60,85,92, 930,-840,716,119, 9,280,14700,1940, 111,10,11,3820,37700}
};

inline void head9(State& s, const u32* p) {
    s.reset(p[0]);
    const u32 t = p[4];
    Head h = heads[t];
    const i32 x = i32(p[0])-64, d = i32(p[1])-64, b = i32(p[3]);
    i32 slowTrim=256, floorTrim=0, strikeBend=466;
    // The mid tom's loose head loses contact with the stick more slowly.
    // Interpolate through the low register. A tightly damped stroke keeps
    // more of the initial excitation, including the noise component.
    if (t==1 && p[0]<56) {
        const i32 focus = p[0]<24 ? 64 : (56-i32(p[0]))*2;
        i32 contact = 100-i32(p[1])*5;
        if (contact>4*(40-i32(p[0]))) contact=4*(40-i32(p[0]));
        if (contact>4*(88-b)) contact=4*(88-b);
        if (contact<0) contact=0;
        const auto blend = [&](i32 normal, i32 loose, i32 dry, i32 noisy) {
            const i32 strike = (dry*(127-i32(p[2])) + noisy*i32(p[2]))/127;
            const i32 low = (strike*contact + loose*(100-contact))/100;
            return (normal*(64-focus) + low*focus)>>6;
        };
        h.topDelay = blend(75,83,75,65);
        h.lowerDelay = blend(51,56,51,33);
        h.strikeDelay = blend(78,93,90,78);
        h.slow += blend(0,0,0,350);
        slowTrim += blend(0,0,0,21);
        h.snap += blend(0,0,5,0);
        floorTrim = blend(0,0,100,0);
        h.noise = blend(13,11,13,13);
        h.cutoff = blend(-260,-305,-170,-215);
        h.weight = blend(12700,14800,12700,12700);
        h.impact = blend(120,130,98,120);
        h.band = blend(15,12,15,30);
        h.low = blend(25,2,8,50);
        h.edge = blend(37700,53450,25700,55700);
        strikeBend = blend(466,456,466,466);
    }
    const i32 pitch = 97392+x*507;
    s.delta[0] = pitch*h.root>>4;
    s.delta[1] = pitch*h.lower>>4;
    s.delta[2] = pitch*h.strike>>4;
    // The remaining oscillator slots are free for latched strike gains.
    s.delta[3] = t;
    s.delta[4] = strikeBend;
    s.delta[5] = h.edge;
    s.phase[3] = h.impact;
    s.phase[4] = h.band;
    s.phase[5] = h.low;
    s.phase[0] = 0u-s.delta[0]*u32(h.topDelay-32);
    s.phase[1] = 0u-s.delta[1]*u32(h.lowerDelay-32);
    s.phase[2] = 0u-s.delta[2]*u32(h.strikeDelay-32);
    const i32 moment = h.tensionDelay + 554000000/(s.delta[0]>>1)/2;
    s.repeat = (moment-16)>>5;
    const i32 fast = h.fast+b*5/2+x/2;
    const i32 slow = fast*9+h.slow;
    s.sweep.level = s.tail.level = 0x7fffffff;
    s.sweep.rate = 0x7fffffff-(0x7fffffff/(fast+16))*32;
    s.tail.rate = 0x7fffffff-(0x7fffffff/(slow+16))*32;
    const i32 hi = (97392*h.root)>>14;
    s.bend = hi*(b*h.depth/(b+68))*(256+x*5/6)/256;
    s.bend = (s.bend>>8)*256;
    s.hp = (hi*(b*(164-b/3)/78)>>8)*slowTrim;
    s.snap.set(h.snap);
    const i32 tau = 3120+d*12-(d*d*(d<0 ? 4 : 2)>>6);
    const i32 length = t==0 ? tau*3/2 : tau;
    s.lp = floorTrim+380-d*5+(d*d>>5);
    s.amp.level = 0x7fffffff;
    s.amp.rate = 0x7fffffff-(0x7fffffff/(length+16))*32;
    s.body = 0;
    s.bite = i32(p[2])*h.noise;
    s.colour = h.cutoff+(i32(s.delta[0])>>14);
    s.next = 0;
    s.mix = 0;
    s.extra = h.weight+(d<0 ? d*102 : d*17);
}
// With constant block pitch, each pass needs just one phase and stride.
// Keep the oscillator and filter loops separate on register-limited DSPs.
__attribute__((noinline)) inline void strikeNoise(State& s, i32* tap) {
    const i32 band=s.phase[4], low=s.phase[5], cutoff=s.colour, noise=s.bite;
    Filter filter=s.filter;
    u32 seed=s.seed;
    for (u32 i=0; i<32; ++i) {
        seed=seed*1664525u+1013904223u;
        const i32 n=i32(seed)>>16;
        const i32 air=filter.pass(n,cutoff,22000);
        tap[i]+=frac(n,noise)+(air*band>>7)+(filter.low*low>>7);
    }
    s.seed=seed;
    s.filter=filter;
}

__attribute__((noinline)) inline void head9Block(State& s, i32* out) {
    if (!s.next) {
        for (u32 i=0; i<32; ++i) out[i]=0;
        s.next=1;
        return;
    }
    const Head& h = heads[s.delta[3]];
    i32 bend = 0;
    if (s.repeat) --s.repeat;
    else {
        bend = s.sweep.scale(s.bend)+s.tail.scale(s.hp);
        s.sweep.step();
        s.tail.step();
    }
    // Interpolate the product of the rising and falling envelopes.
    s.amp.step();
    s.mix += frac(0x7fffffff-s.mix,h.rise);
    const i32 pressure = s.amp.scale(47400)-s.lp;
    const i32 end = frac(s.mix,pressure>32767 ? 32767 : pressure<0 ? 0 : pressure);
    const i32 step = (end-s.body)>>5;
    i32 gain = s.body;
    s.body = end;
    const u32 da = s.delta[0]+bend;
    const u32 db = s.delta[1]+(bend>>10)*(s.delta[3]==2 ? 695 : 683);
    const u32 dc = s.delta[2]+(bend>>8)*s.delta[4];
    // Apply the body envelope independently of the strike.
    u32 a=s.phase[0], b=s.phase[1], c=s.phase[2];
    const i32 weight=s.extra, bias=h.bias;
    for (u32 i=0; i<32; ++i) {
        a+=da;
        out[i]=interpolate(membrane,a)-bias;
    }
    for (u32 i=0; i<32; ++i) {
        b+=db;
        out[i]=opxy::q31::multiply(out[i]+frac(interpolate(membrane,b),weight),gain);
        gain+=step;
    }
    s.phase[0]=a;
    s.phase[1]=b;
    const i32 impact=s.phase[3];
    i32 tap[32];
    for (u32 i=0; i<32; ++i) {
        c+=dc;
        tap[i]=(interpolate(membrane,c)*impact)>>7;
    }
    s.phase[2]=c;
    strikeNoise(s,tap);
    Env snap=s.snap;
    if (s.next<97) {
        for (u32 i=0; i<32; ++i) {
            out[i]+=snap.scale(tap[i]);
            snap.step();
            const i32 age=i32(s.next++);
            out[i]=age<48 ? age*i32(s.delta[5]) : shape((out[i]*(age-48)+4000*(96-age))>>6);
        }
    } else {
        for (u32 i=0; i<32; ++i) {
            out[i]=shape(out[i]+snap.scale(tap[i]));
            snap.step();
        }
    }
    s.snap=snap;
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
inline void trigger(State& s, const u32* p) { synth::snare8(s,p); }
inline void render(State& s, i32* out) { synth::snare8Block(s,out); }
}
namespace tx9sd {
using synth::State;
using synth::idle;
inline void trigger(State& s, const u32* p) { synth::snare9(s,p); }
inline void render(State& s, i32* out) { synth::snare9Block(s,out); }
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
