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

int main() {
    static Audio a, b;
    u32 seed = 20261227;
    for (u32 m = 8; m < kit::models; ++m) {
        const auto* defaults = kit::engine_defaults[kit::model[m].engine];
        u8 knobs[8];
        for (u32 slot = 0; slot < parameter_count(m); ++slot) {
            std::memcpy(knobs, defaults, sizeof knobs);
            for (u8 value : {0, 16, 32, 48, 64, 80, 96, 112, 127}) {
                knobs[slot] = value;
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
    return failures ? 1 : 0;
}
