// Sound regressions for the synthesized TX8 and TX9 instruments.
#include "../engine.cpp"
#include <cstdio>
#include <cstring>
#include <initializer_list>
using namespace txkit;

static u32 failures;
static void check(bool ok, u32 model, const char* what) {
    if (!ok) {
        std::fprintf(stderr, "%s %s %s\n", kit::model[model].family, kit::model[model].name, what);
        ++failures;
    }
}

struct Audio { i32 frames[64 * 128]; };
static void strike(u32 m, const u8* knobs, Audio& a) {
    Voice v{};
    Shared sh{};
    initialize(v, sh, 1);
    drum_select(v, sh, 1, m);
    start(v, sh, 1);
    const u32 pitch[64] = {};
    i32 params[8] = {};
    for (unsigned s = 0; s < 8; ++s) params[s] = i32(knobs[s]) << 24;
    for (unsigned b = 0; b < 128; ++b)
        render(v, sh, 1, a.frames + b * 64, params, pitch);
    i32 peak = 0;
    for (i32 y : a.frames) {
        if (y > peak) peak = y;
        check(y > -0x7fffffff && y < 0x7fffffff, m, "clipped");
    }
    check(peak > 10000000, m, "missing attack");
}

// Every table cell and all 12 interpolation bits, including the wrap
// back to the first sample. The reference uses adjacent samples only.
static bool interpolation() {
    for (const i32* table : {synth::cycle, synth::membrane, synth::shell9, synth::skin9}) {
        for (u32 i=0; i<256; ++i) {
            const i32 a=i16(table[i]), b=i16(table[(i+1)&255]);
            for (u32 f=0; f<4096; ++f) {
                const u32 phase=(i<<24)|(f<<12)|4095;
                const i32 want=a+(((b-a)*i32(f))>>12);
                if (synth::interpolate(table,phase)!=want) return false;
                if (table==synth::cycle) {
                    const i32* pair=synth::quadrature+2*i;
                    const u32 delta=opxy::q15::multiply_pair(pair[1],i16(f*8));
                    const u32 xy=opxy::q15::add_pair(pair[0],delta);
                    if (opxy::q15::low(xy)!=want ||
                        opxy::q15::high(xy)!=synth::wave(phase+0x40000000u)) return false;
                }
            }
        }
    }
    return true;
}

int main() {
    check(interpolation(),9,"wavetable interpolation changed");
    static Audio a, b;
    u32 seed = 20261227;
    for (u32 m = 8; m < kit::models; ++m) {
        const auto* defaults = kit::engine_defaults[kit::model[m].engine];
        u8 knobs[8];
        for (u32 slot = 0; slot < parameter_count(m); ++slot) {
            std::memcpy(knobs, defaults, sizeof knobs);
            for (u32 value = 0; value < 128; ++value) {
                knobs[slot] = u8(value);
                strike(m, knobs, value == 0 ? a : b);
            }
            check(std::memcmp(&a, &b, sizeof a) != 0, m, parameter_name(m,slot));
        }
        for (u32 sweep = 0; sweep < 36; ++sweep) {
            for (auto& k : knobs) {
                seed = seed * 1664525u + 1013904223u;
                k = sweep < 3 ? u8(sweep * 127 / 2) : u8(seed >> 25);
            }
            strike(m, knobs, a);
        }
    }
    // The bass drum's tone sweeps across both stages, while SIGH
    // bends only the freely ringing head after the strike.
    u8 dry[8] = {64, 64, 64, 64, 0};
    u8 bent[8] = {64, 64, 64, 64, 127};
    strike(8, dry, a);
    strike(8, bent, b);
    check(std::memcmp(a.frames, b.frames, 220*sizeof(i32)) == 0, 8, "bend changed strike");
    check(std::memcmp(a.frames+320, b.frames+320, 512*sizeof(i32)) != 0, 8, "no pitch sweep");
    // A strong strike on a loosely tuned conga head keeps the
    // attack ringing. A tight head should lose more level by 80 ms.
    u8 loose[8] = {122, 123, 110, 99, 13};
    u8 tight[8] = {122, 123, 110, 99, 100};
    strike(16, loose, a);
    strike(16, tight, b);
    i64 looseSum = 0, tightSum = 0;
    for (unsigned i=3500; i<4800; ++i) {
        looseSum += a.frames[i] < 0 ? -i64(a.frames[i]) : a.frames[i];
        tightSum += b.frames[i] < 0 ? -i64(b.frames[i]) : b.frames[i];
    }
    check(looseSum > tightSum, 16, "expected slower release at low tuning");
    // The damper must not change the strike. A longer gate lets the
    // resonator ring well past the shortest contact time.
    constexpr u32 clave = 20;
    u8 shortGate[8] = {64, 112, 0};
    u8 longGate[8] = {64, 112, 127};
    strike(clave, shortGate, a);
    strike(clave, longGate, b);
    check(std::memcmp(a.frames,b.frames,320*sizeof(i32)) == 0, clave, "gate changed attack");
    i64 shortSum = 0, longSum = 0;
    for (unsigned i = 1000; i < 1800; ++i) {
        shortSum += a.frames[i] < 0 ? -i64(a.frames[i]) : a.frames[i];
        longSum += b.frames[i] < 0 ? -i64(b.frames[i]) : b.frames[i];
    }
    check(longSum > 10*shortSum, clave, "gate failed to damp the bar");
    // Exercise independent control corners as well as linked sweeps.
    for (u32 m : {8u,9u,10u,12u,13u,14u,15u,16u,17u,18u,20u,24u,25u,27u,28u,29u,30u}) {
        for (u32 bits=0; bits < (1u << parameter_count(m)); ++bits) {
            u8 knobs[8] = {};
            for (u32 j=0; j<parameter_count(m); ++j)
                knobs[j] = (bits & (1u<<j)) ? 127 : 0;
            strike(m,knobs,a);
        }
    }
    return failures ? 1 : 0;
}
