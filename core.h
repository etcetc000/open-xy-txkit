#pragma once
// TX Kit: the TX6 ("606"), TX8 ("808") and TX9 ("909")
// drums as an OP-XY drum kit of 31 models in three groups. Each key holds a
// model (Shift + encoder 1), its choke group and its model's controls:
// pitch, decay, then the engine's own, accent last. kit.h holds the layout;
// engines/ 23 engines.
#include <opxy/audio.hpp>
#include "dsp.hpp"
#include "kit.h"
#include "engines/drums.hpp"
#include "engines/tx6bd.hpp"
#include "engines/tx6sd.hpp"
#include "engines/tx6cp.hpp"
#include "engines/tx6lt.hpp"
#include "engines/tx6ht.hpp"
#include "engines/tx6ch.hpp"
#include "engines/tx6oh.hpp"
#include "engines/tx6cy.hpp"

namespace txkit {
struct Voice {
    u32 model;     // the played key's model, from drum_select
    u32 engine;    // the engine sounding (kit::Engine)
    u32 gain;      // the hit's output gain (engine.cpp output_gain)
    u32 pending;   // bit 0: a note started, the hit begins at the next render; bit 1: settled
    u32 quiet;     // consecutive quiet blocks once the engine is idle
    i32 top;       // the hit's loudest block so far (engine level, before the gain)
    u32 faint;     // consecutive idle blocks at least 66 dB below top
    union {
        tx6bd::State e0; tx8bd::State e1; tx9bd::State e2;
        tx6sd::State e3; tx8sd::State e4; tx9sd::State e5;
        tx6cp::State e6; tx8cp::State e7; tx9cp::State e8;
        tx8rs::State e9; tx9rs::State e10;
        tx6lt::State e11; tx6ht::State e12; tx8xt::State e13; tx9xt::State e14;
        tx6ch::State e15; tx6oh::State e16; tx8hh::State e17;
        tx6cy::State e18; tx8cy::State e19;
        tx8cb::State e20; tx8cl::State e21; tx8ma::State e22;
    } u;
};
struct Shared { u32 unused; };

// The drum kind's callbacks (SDK docs/api.md, synthesis drum kits).
void drum_defaults(u32 key, u8* model, u8* controls);
const char* model_name(u32 model);
const char* parameter_name(u32 model, u32 slot);
u32 parameter_count(u32 model);

namespace kit {
// The package parameters of a model's hit: each from its control slot (ACC
// full), TYPE from the model, clamped to the package's range.
inline void package_values(u32 m, const u8* controls, u32* p) {
    const Model& d = model[m < models ? m : 0];
    for (u32 i = 0; i < 7; ++i) {
        const u32 slot = param_slot[d.engine][i];
        u32 v = slot < 8 ? (accent(d.engine, slot) ? 127 : controls[slot]) : slot == 8 ? d.type : 0;
        if (v < param_min[d.engine][i]) v = param_min[d.engine][i];
        if (v > param_max[d.engine][i]) v = param_max[d.engine][i];
        p[i] = v;
    }
}
}
}
