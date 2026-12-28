#include "core.h"
#include "kit_hit.h"
#include "native/gain.hpp"
#include "native/peak.hpp"
#include "native/prefetch.hpp"

// TX Kit. A key's model comes from drum_select; its controls arrive as the
// track's parameters (key value plus track offset, clamped). The model and
// every control are latched at the first render. Each engine
// renders 32-sample Q23 blocks; two make an OP-XY block.
namespace txkit {
void drum_defaults(u32 key, u8* model, u8* controls) {
    const u32 k = key >= 53 && key < 53 + kit::keys ? key - 53 : 0;
    const u32 m = kit::key_model[k];
    *model = static_cast<u8>(m);
    for (u32 s = 0; s < 8; ++s) controls[s] = kit::engine_defaults[kit::model[m].engine][s];
}
const char* model_name(u32 model) { return kit::model[model < kit::models ? model : 0].name; }
// ACC is always full (kit::package_values) and is not a key control; it is
// each engine's last, so the count stops before it.
const char* parameter_name(u32 model, u32 slot) {
    const u32 e = kit::model[model < kit::models ? model : 0].engine;
    return slot < 8 && !kit::accent(e, slot) ? kit::engine_labels[e][slot] : "";
}
u32 parameter_count(u32 model) {
    const u32 e = kit::model[model < kit::models ? model : 0].engine;
    u32 count = 0;
    while (count < 8 && kit::engine_labels[e][count][0] && !kit::accent(e, count)) ++count;
    return count;
}

namespace {
inline void trigger_engine(Voice& v, const u32* p) {
    switch (v.engine) {
    case kit::TX6BD: tx6bd::trigger(v.u.e0, p); break;
    case kit::TX8BD: tx8bd::trigger(v.u.e1, p); break;
    case kit::TX9BD: tx9bd::trigger(v.u.e2, p); break;
    case kit::TX6SD: tx6sd::trigger(v.u.e3, p); break;
    case kit::TX8SD: tx8sd::trigger(v.u.e4, p); break;
    case kit::TX9SD: tx9sd::trigger(v.u.e5, p); break;
    case kit::TX6CP: tx6cp::trigger(v.u.e6, p); break;
    case kit::TX8CP: tx8cp::trigger(v.u.e7, p); break;
    case kit::TX9CP: tx9cp::trigger(v.u.e8, p); break;
    case kit::TX8RS: tx8rs::trigger(v.u.e9, p); break;
    case kit::TX9RS: tx9rs::trigger(v.u.e10, p); break;
    case kit::TX6LT: tx6lt::trigger(v.u.e11, p); break;
    case kit::TX6HT: tx6ht::trigger(v.u.e12, p); break;
    case kit::TX8XT: tx8xt::trigger(v.u.e13, p); break;
    case kit::TX9XT: tx9xt::trigger(v.u.e14, p); break;
    case kit::TX6CH: tx6ch::trigger(v.u.e15, p); break;
    case kit::TX6OH: tx6oh::trigger(v.u.e16, p); break;
    case kit::TX8HH: tx8hh::trigger(v.u.e17, p); break;
    case kit::TX6CY: tx6cy::trigger(v.u.e18, p); break;
    case kit::TX8CY: tx8cy::trigger(v.u.e19, p); break;
    case kit::TX8CB: tx8cb::trigger(v.u.e20, p); break;
    case kit::TX8CL: tx8cl::trigger(v.u.e21, p); break;
    default: tx8ma::trigger(v.u.e22, p); break;
    }
}
// One 32-sample block; returns whether the engine has nothing scheduled.
inline bool render_engine(Voice& v, i32* out) {
    switch (v.engine) {
    case kit::TX6BD: tx6bd::render(v.u.e0, out); return tx6bd::idle(v.u.e0);
    case kit::TX8BD: tx8bd::render(v.u.e1, out); return tx8bd::idle(v.u.e1);
    case kit::TX9BD: tx9bd::render(v.u.e2, out); return tx9bd::idle(v.u.e2);
    case kit::TX6SD: tx6sd::render(v.u.e3, out); return tx6sd::idle(v.u.e3);
    case kit::TX8SD: tx8sd::render(v.u.e4, out); return tx8sd::idle(v.u.e4);
    case kit::TX9SD: tx9sd::render(v.u.e5, out); return tx9sd::idle(v.u.e5);
    case kit::TX6CP: tx6cp::render(v.u.e6, out); return tx6cp::idle(v.u.e6);
    case kit::TX8CP: tx8cp::render(v.u.e7, out); return tx8cp::idle(v.u.e7);
    case kit::TX9CP: tx9cp::render(v.u.e8, out); return tx9cp::idle(v.u.e8);
    case kit::TX8RS: tx8rs::render(v.u.e9, out); return tx8rs::idle(v.u.e9);
    case kit::TX9RS: tx9rs::render(v.u.e10, out); return tx9rs::idle(v.u.e10);
    case kit::TX6LT: tx6lt::render(v.u.e11, out); return tx6lt::idle(v.u.e11);
    case kit::TX6HT: tx6ht::render(v.u.e12, out); return tx6ht::idle(v.u.e12);
    case kit::TX8XT: tx8xt::render(v.u.e13, out); return tx8xt::idle(v.u.e13);
    case kit::TX9XT: tx9xt::render(v.u.e14, out); return tx9xt::idle(v.u.e14);
    case kit::TX6CH: tx6ch::render(v.u.e15, out); return tx6ch::idle(v.u.e15);
    case kit::TX6OH: tx6oh::render(v.u.e16, out); return tx6oh::idle(v.u.e16);
    case kit::TX8HH: tx8hh::render(v.u.e17, out); return tx8hh::idle(v.u.e17);
    case kit::TX6CY: tx6cy::render(v.u.e18, out); return tx6cy::idle(v.u.e18);
    case kit::TX8CY: tx8cy::render(v.u.e19, out); return tx8cy::idle(v.u.e19);
    case kit::TX8CB: tx8cb::render(v.u.e20, out); return tx8cb::idle(v.u.e20);
    case kit::TX8CL: tx8cl::render(v.u.e21, out); return tx8cl::idle(v.u.e21);
    default: tx8ma::render(v.u.e22, out); return tx8ma::idle(v.u.e22);
    }
}
// A finished hit: idle and below -96 dBFS (Q23 128) for 64 blocks (93 ms).
// TX6 BD holds a residue between -108 and -90 dBFS for ten seconds; every
// other engine reaches -96 dBFS within a few ms of -108.
const i32 quiet_floor = 128;
const u32 quiet_blocks = 64;
// A hit also ends once it is idle and has stayed 66 dB below its own loudest
// block for 8 blocks (12 ms): one more block fades it to zero (1.5 ms), so
// freeing the voice does not click, and it then reads as finished.
const i32 tail_floor = 1076291;   // -66 dB, Q31
const u32 tail_blocks = 8;
static_assert(opxy::block_frames == 64, "the tail fade spans one 64-frame block");
// Each model's output gain is in kit_hit.h (hit_model), with its engine and TYPE.
}

inline void initialize(Voice& v, Shared&, u32) {
    v.model = 0;
    v.engine = kit::engines;  // none yet: a new voice's state starts zeroed
    v.gain = kit::hit_model[0].gain;
    v.pending = 0;
    v.quiet = quiet_blocks;   // silent until a note starts
    v.top = 0;
    v.faint = 0;
}
// The hit's first lines start filling here (native/prefetch.hpp), ahead of the
// adapter's own start and render preamble: the model's entry (drum_select set the
// model on the key's last render; a new key's model differs only on its first hit)
// and as much of the voice as its engine reads and writes (the rest of the union
// is not touched). No value changes.
inline void start(Voice& v, Shared&, u32) {
    v.pending = 1;
    const kit::HitModel& model = kit::hit_model[v.model < kit::models ? v.model : 0];
    prefetch(&model, sizeof model);
    prefetch(&v, 4u * model.words);
}
inline void destroy(Voice&, Shared&, u32) {}
inline void drum_select(Voice& v, Shared&, u32, u32 model) { v.model = model < kit::models ? model : 0; }
// A finished hit frees its voice before stock's amplitude envelope ends.
inline bool finished(const Voice& v, const Shared&) { return v.quiet >= quiet_blocks; }
// Settled: the hit's engine was idle at its last block (nothing delayed, no burst
// or event still to come; its controls were latched at the hit), so it can only
// decay from here. The SDK's idle cut (SDK 027) then fades the voice out once its
// output has stayed below the project's idle threshold, relative to the hit's own
// peak, for a few blocks.
inline bool settled(const Voice& v, const Shared&) { return (v.pending & 2u) != 0; }

// Notes play the key's sound at its own pitch control, so the
// note's pitch is not used.
inline void render(Voice& v, Shared&, u32, opxy::Output output, opxy::Parameters parameters, opxy::Pitch) {
    if (v.pending & 1u) {
        const kit::HitModel& model = kit::hit_model[v.model];
        // Each parameter source's word (kit::hit_words): the controls, TYPE, none, ACC full.
        u32 w[11];
        for (u32 s = 0; s < 8; ++s) {
            const i32 value = parameters[s];
            w[s] = value <= 0 ? 0 : static_cast<u32>(value) >> 24;
        }
        w[8] = model.type;
        w[9] = 0;
        w[10] = 127;
        // A hit on another engine than the voice's last starts from a cleared
        // state, as a new voice's first hit does (the SDK zeroes a new
        // voice): the engines run INIT once per voice (their magic words) and
        // would otherwise read the other engine's state as their own. Only the new engine's state
        // is cleared (its voice words, model.words): it reads no more of the
        // union, and the union's other words are cleared by whichever engine
        // next takes them. Cleared word by word: as one memset, GCC 8 formed
        // its length 4 words - 28 as (words + 0x3ffffff9) << 2, an add-and-shift
        // that relies on the shift wrapping (the Blackfin simulator saturates it).
        typedef u32 __attribute__((__may_alias__)) Word;
        const u32 engine = model.engine;
        if (engine != v.engine && v.engine != kit::engines) {
            Word* const word = reinterpret_cast<Word*>(&v);
            for (u32 i = __builtin_offsetof(Voice, u) / 4; i < model.words; ++i) word[i] = 0;
        }
        v.engine = engine;
        v.gain = model.gain;
        u32 p[7];
        kit::hit_words(model, w, p);
        trigger_engine(v, p);
        v.pending = 0;
        v.quiet = 0;
        v.top = 0;
        v.faint = 0;
    }
    if (v.quiet >= quiet_blocks) {
        for (u32 i = 0; i < opxy::block_frames; ++i) output[i] = 0;
        return;
    }
    bool idle = render_engine(v, output);
    idle = render_engine(v, output + 32) && idle;
    // Q23 to Q31 at the hit's model gain, y = floor(x * gain / 2^8),
    // saturated so a hit louder than the sweep clips instead of wrapping.
    const i32 gain = static_cast<i32>(v.gain);
    // The largest magnitude (saturated: -2^31 reads as 2^31 - 1) and the
    // smallest sample, which shows a -2^31 (no engine makes one).
    i32 least;
    const i32 most = peak(output, opxy::block_frames, &least);
    const bool wrapped = least == -0x7fffffff - 1;
    // Below 2^39 / gain (every hit up to the sweep's loudest) no sample
    // saturates. With gain = 256 high + low, y = x * high + floor(x * low /
    // 2^8): the first is exact in 32 bits there (|x * high| <= |x| * gain /
    // 2^8 < 2^31), the second is one native Q31 multiply by low * 2^23, so
    // no 64-bit product per sample (native/gain.hpp). Gains are below 2^23.
    if (!wrapped && opxy::q31::wide(most, gain) >> 39 == 0) {
        apply_gain(output, opxy::block_frames, gain);
    } else {
        // One 32 x 32 multiply (q31::wide) gives the product's two words, with
        // no 64-bit runtime call: y is the high word's low byte over the low
        // word's top 24 bits, exact while the high word is within -128..127.
        for (u32 i = 0; i < opxy::block_frames; ++i) {
            const i64 product = opxy::q31::wide(output[i], gain);
            const i32 high = static_cast<i32>(product >> 32);
            const i32 y = static_cast<i32>(static_cast<u32>(high) << 24 | static_cast<u32>(product) >> 8);
            output[i] = high > 127 ? 0x7fffffff : high < -128 || y == -0x7fffffff - 1 ? -0x7fffffff : y;
        }
    }
    v.pending = idle ? 2u : 0u;
    // The tail's last block: a linear fade to zero, (x >> 6) * (63 - i), which
    // cannot overflow; from the next block the voice is finished and silent.
    if (v.faint >= tail_blocks) {
        for (u32 i = 0; i < opxy::block_frames; ++i)
            output[i] = (output[i] >> 6) * static_cast<i32>(opxy::block_frames - 1 - i);
        v.quiet = quiet_blocks;
        return;
    }
    // Quiet: every magnitude below the floor, as the OR of them was (which
    // x = -2^31 also left below it).
    const bool hushed = most < quiet_floor || wrapped;
    v.quiet = idle && hushed ? v.quiet + 1 : 0;
    // Faint: 66 dB below the hit's loudest block (the gain is the hit's own,
    // so the engine level gives the same ratio as the output).
    if (most > v.top) v.top = most;
    v.faint = idle && most <= opxy::q31::multiply(v.top, tail_floor) ? v.faint + 1 : 0;
}
}
