// The kit around the engines: key defaults, voice reuse, model changes between
// and during hits, overlapping voices, tail retirement and finished().
#include "../engine.cpp"
#include <cstdio>
#include <opxy/q31.hpp>
#include <cstring>

using namespace txkit;
static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { std::fprintf(stderr, __VA_ARGS__); std::fputc('\n', stderr); ++failures; } } while (0)

static void controls_to_parameters(const u8* c, i32* p) {
    for (u32 s = 0; s < 8; ++s) p[s] = c[s] >= 127 ? 0x7fffffff : i32(u32(c[s]) << 24);
}
// A hit of `blocks` OP-XY blocks; returns the peak and how many blocks sounded.
struct Hit { i32 peak; u32 last; bool retired; };
static Hit play(Voice& v, Shared& sh, u32 model, const i32* params, u32 blocks, i32* keep = 0) {
    static const u32 pitch[64] = {};
    i32 out[64];
    Hit h = {0, 0, false};
    drum_select(v, sh, 1, model);
    start(v, sh, 1);
    for (u32 b = 0; b < blocks; ++b) {
        drum_select(v, sh, 1, model);
        render(v, sh, 1, out, params, pitch);
        for (u32 i = 0; i < 64; ++i) {
            const i32 m = out[i] < 0 ? -out[i] : out[i];
            if (m > h.peak) h.peak = m;
            if (m > 128 * 128) h.last = b + 1;
            if (keep) keep[b * 64 + i] = out[i];
        }
        if (v.quiet >= 64) { h.retired = true; break; }
    }
    return h;
}

int main() {
    Shared sh{};
    // Key defaults: a valid model, and every used package parameter named.
    for (u32 key = 53; key < 77; ++key) {
        u8 model = 255, c[8];
        drum_defaults(key, &model, c);
        CHECK(model < kit::models, "key %u model %u", key, model);
        const u32 e = kit::model[model].engine;
        for (u32 i = 0; i < 7; ++i) {
            const u32 s = kit::param_slot[e][i];
            CHECK(s >= 8 || kit::engine_labels[e][s][0], "key %u engine %u param %u unnamed", key, e, i);
        }
    }
    // Every model at its defaults: sounds, stays within the declared peak,
    // retires (and reports finished), and sounds again when the voice is reused.
    for (u32 m = 0; m < kit::models; ++m) {
        u8 c[8];
        for (u32 s = 0; s < 8; ++s) c[s] = kit::engine_defaults[kit::model[m].engine][s];
        i32 params[8];
        controls_to_parameters(c, params);
        static Voice v;
        std::memset(&v, 0x5a, sizeof v);
        initialize(v, sh, 1);
        CHECK(finished(v, sh), "a new voice is not finished");
        Hit a = play(v, sh, m, params, 13782);   // 20 s
        const char* f = kit::model[m].family; const char* n = kit::model[m].name;
        CHECK(a.peak > 0, "%s %s silent", f, n);
        CHECK(a.peak >= 679093956, "%s %s peak %d, below -10 dBFS", f, n, a.peak);
        CHECK(a.retired && finished(v, sh), "%s %s never retires", f, n);
        Hit b = play(v, sh, m, params, 200);
        CHECK(b.peak > 0, "%s %s silent when reused", f, n);
        std::printf("%s %-3s peak %5.1f%% tail %5u ms\n", f, n, a.peak / 21474836.48, a.last * 64 * 1000 / 44100);
    }
    // Settled, for the SDK's idle cut: never before the hit's first block, and
    // once the cut would take a voice (settled, its block peak below the threshold
    // times the hit's peak for 8 blocks in a row, at -30 and -48 dB), nothing after
    // is louder than twice that threshold: settled hits only decay.
    for (u32 m = 0; m < kit::models; ++m) {
        u8 c[8];
        for (u32 s = 0; s < 8; ++s) c[s] = kit::engine_defaults[kit::model[m].engine][s];
        i32 params[8];
        controls_to_parameters(c, params);
        const char* f = kit::model[m].family; const char* n = kit::model[m].name;
        static const u32 pitch[64] = {};
        static const i32 floors[2] = {67908514, 8551995};  // -30 dB, -48 dB of 2^31
        for (u32 k = 0; k < 2; ++k) {
            static Voice v;
            std::memset(&v, 0x5a, sizeof v);
            initialize(v, sh, 1);
            drum_select(v, sh, 1, m);
            start(v, sh, 1);
            CHECK(!settled(v, sh), "%s %s settled before its first block", f, n);
            i32 out[64], reference = 0, limit = 0;
            u32 quiet = 0, cut_at = 0;
            bool settled_once = false;
            for (u32 b = 0; b < 13782 && (b == 0 || v.quiet < 64); ++b) {
                drum_select(v, sh, 1, m);
                render(v, sh, 1, out, params, pitch);
                i32 most = 0;
                for (u32 i = 0; i < 64; ++i) {
                    const i32 a = out[i] < 0 ? (out[i] == -0x7fffffff - 1 ? 0x7fffffff : -out[i]) : out[i];
                    if (a > most) most = a;
                }
                settled_once = settled_once || settled(v, sh);
                if (cut_at) {
                    CHECK(most <= 2 * limit + 1, "%s %s louder after the cut at -%s dB: %d over %d, block %u",
                          f, n, k ? "48" : "30", most, limit, b);
                    continue;
                }
                if (most > reference) reference = most;
                limit = opxy::q31::multiply(reference, floors[k]);
                quiet = settled(v, sh) && reference > 0 && most <= limit ? quiet + 1 : 0;
                if (quiet >= 8) cut_at = b;
            }
            CHECK(settled_once, "%s %s never settled", f, n);
            if (!k) std::printf("%s %-3s cut at -30 dB after %5u ms\n", f, n, cut_at * 64 * 1000 / 44100);
        }
    }
    // The -66 dB tail rule: a hit that ends by it ends with a fade block whose
    // last sample is zero and which is no louder than 12 dB over the -66 dB
    // floor (a tail may rise a little after its 8 faint blocks); the voice reads
    // finished from then on and renders silence.
    for (u32 m = 0; m < kit::models; ++m) {
        u8 c[8];
        for (u32 s = 0; s < 8; ++s) c[s] = kit::engine_defaults[kit::model[m].engine][s];
        i32 params[8];
        controls_to_parameters(c, params);
        const char* f = kit::model[m].family; const char* n = kit::model[m].name;
        static const u32 pitch[64] = {};
        static Voice v;
        std::memset(&v, 0x5a, sizeof v);
        initialize(v, sh, 1);
        drum_select(v, sh, 1, m);
        start(v, sh, 1);
        i32 out[64], top = 0;
        bool faded = false;
        for (u32 b = 0; b < 13782 && (b == 0 || !finished(v, sh)); ++b) {
            const bool fade = b > 0 && v.faint >= tail_blocks;
            drum_select(v, sh, 1, m);
            render(v, sh, 1, out, params, pitch);
            i32 most = 0;
            for (u32 i = 0; i < 64; ++i) {
                const i32 a = out[i] < 0 ? -out[i] : out[i];
                if (a > most) most = a;
            }
            if (most > top) top = most;
            if (fade) {
                faded = true;
                CHECK(out[63] == 0, "%s %s fade ends at %d", f, n, out[63]);
                CHECK(most <= 4 * opxy::q31::multiply(top, tail_floor), "%s %s fade block at %d, peak %d", f, n, most, top);
                CHECK(finished(v, sh), "%s %s not finished after its fade", f, n);
            }
        }
        CHECK(finished(v, sh), "%s %s never finished", f, n);
        if (faded) {
            render(v, sh, 1, out, params, pitch);
            for (u32 i = 0; i < 64; ++i) CHECK(out[i] == 0, "%s %s sounds after its fade", f, n);
        }
    }
    // Models of one engine differ only by TYPE.
    CHECK(kit::model[kit::key_model[2]].engine == kit::TX8XT && kit::model[kit::key_model[13]].engine == kit::TX8XT &&
          kit::model[kit::key_model[2]].type != kit::model[kit::key_model[13]].type, "TX8 HT and HC share TX8XT by TYPE");
    // A hit is independent of what the voice played before, and the model
    // is latched at the hit: changing the key's model mid-tail changes nothing.
    {
        u8 c[8];
        u8 model;
        drum_defaults(53, &model, c);   // TX8 BD
        i32 params[8];
        controls_to_parameters(c, params);
        static i32 fresh[64 * 200], reused[64 * 200], switched[64 * 200];
        static Voice v;
        std::memset(&v, 0, sizeof v);
        initialize(v, sh, 1);
        play(v, sh, model, params, 200, fresh);
        // The same voice after a different model's hit.
        u8 c2[8];
        u8 model2;
        drum_defaults(58, &model2, c2);   // TX8 CP
        i32 params2[8];
        controls_to_parameters(c2, params2);
        play(v, sh, model2, params2, 50);
        play(v, sh, model, params, 200, reused);
        CHECK(!std::memcmp(fresh, reused, sizeof fresh), "a reused voice differs from a fresh one");
        // drum_select changing during the hit does not change the sounding engine.
        static const u32 pitch[64] = {};
        initialize(v, sh, 1);
        drum_select(v, sh, 1, model);
        start(v, sh, 1);
        for (u32 b = 0; b < 200; ++b) {
            drum_select(v, sh, 1, b < 10 ? model : model2);
            render(v, sh, 1, switched + 64 * b, b < 10 ? params : params2, pitch);
        }
        CHECK(!std::memcmp(fresh, switched, sizeof fresh), "a hit changed engine or controls mid-tail");
    }
    // Two overlapping voices (as on one key hit twice, or two keys) render
    // exactly as each alone: no shared state.
    {
        u8 ca[8], cb[8], ma, mb;
        drum_defaults(61, &ma, ca);   // TX8 CH
        drum_defaults(63, &mb, cb);   // CY TX8
        i32 pa[8], pb[8];
        controls_to_parameters(ca, pa);
        controls_to_parameters(cb, pb);
        static i32 alone_a[64 * 300], alone_b[64 * 300], both_a[64 * 300], both_b[64 * 300];
        static Voice va, vb;
        std::memset(&va, 0, sizeof va); initialize(va, sh, 1);
        play(va, sh, ma, pa, 300, alone_a);
        std::memset(&vb, 0, sizeof vb); initialize(vb, sh, 2);
        play(vb, sh, mb, pb, 300, alone_b);
        static const u32 pitch[64] = {};
        std::memset(&va, 0, sizeof va); initialize(va, sh, 1);
        std::memset(&vb, 0, sizeof vb); initialize(vb, sh, 2);
        drum_select(va, sh, 1, ma); start(va, sh, 1);
        drum_select(vb, sh, 2, mb); start(vb, sh, 2);
        for (u32 b = 0; b < 300; ++b) {
            render(va, sh, 1, both_a + 64 * b, pa, pitch);
            render(vb, sh, 2, both_b + 64 * b, pb, pitch);
        }
        CHECK(!std::memcmp(alone_a, both_a, sizeof alone_a) && !std::memcmp(alone_b, both_b, sizeof alone_b),
              "overlapping voices interfere");
    }
    // Names and labels follow the model.
    CHECK(!std::strcmp(model_name(kit::key_model[0]), "BD") && !std::strcmp(kit::model[kit::key_model[0]].family, "TX8"), "key 53 is TX8 BD");
    CHECK(!std::strcmp(parameter_name(0, 0), "TUNE"), "TX6 BD label");
    for (u32 m = 0; m < kit::models; ++m) {
        const u32 n = parameter_count(m);
        CHECK(n >= 2 && n <= 6, "model %u has %u controls", m, n);
        for (u32 s = 0; s < n; ++s) CHECK(std::strcmp(parameter_name(m, s), "ACC"), "model %u shows ACC", m);
        for (u32 s = n; s < 8; ++s) CHECK(!parameter_name(m, s)[0], "model %u slot %u named past its count", m, s);
    }
    // kit_hit.h's packed tables give every model the package values kit.h's do, at
    // every level and at seeded random controls.
    {
        u32 seed = 12345;
        for (u32 m = 0; m < kit::models; ++m) {
            CHECK(kit::hit_model[m].engine == kit::model[m].engine && kit::hit_model[m].type == kit::model[m].type,
                  "model %u hit entry", m);
            for (u32 n = 0; n < 1000; ++n) {
                u8 c[8];
                for (u32 s = 0; s < 8; ++s) {
                    seed = seed * 1103515245u + 12345u;
                    c[s] = n < 256 ? u8(n) : u8(seed >> 24);
                }
                u32 a[7], b[7];
                kit::package_values(m, c, a);
                kit::hit_values(kit::hit_model[m], c, b);
                CHECK(!std::memcmp(a, b, sizeof a), "model %u controls %u: hit values differ", m, n);
            }
        }
    }
    if (failures) { std::fprintf(stderr, "FAIL %d\n", failures); return 1; }
    std::printf("PASS kit lifecycle\n");
    return 0;
}
