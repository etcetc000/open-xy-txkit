#include "display.h"

namespace txkit {
inline void display_reset(DisplayState& state) { state.header.reset(); }

namespace {
using namespace opxy::draw;

/// A channel origin in illustration pixels. Shared instruments use different
/// switch positions on the 808 and separate indicators on the 606 and 909.
struct Channel {
    const char* label;
    u32 x;
    bool alternate;
};

// Indexed in kit::model order. No saved parameter or key changes identity.
constexpr Channel channels[] = {
    {"BASS DRUM", 154, false}, {"SNARE DRUM", 190, false},
    {"LOW TOM", 225, false}, {"HIGH TOM", 225, true},
    {"CLOSED HAT", 296, false}, {"OPEN HAT", 296, true},
    {"CYMBAL", 260, false}, {"CLAP", 74, false},

    {"BASS DRUM", 138, false}, {"SNARE DRUM", 165, false},
    {"RIMSHOT", 272, false}, {"CLAP", 298, false},
    {"LOW TOM", 192, false}, {"MID TOM", 218, false}, {"HIGH TOM", 245, false},
    {"LOW CONGA", 192, true}, {"MID CONGA", 218, true}, {"HIGH CONGA", 245, true},
    {"COWBELL", 325, false}, {"MARACAS", 298, true}, {"CLAVES", 272, true},
    {"CLOSED HAT", 405, false}, {"OPEN HAT", 379, false}, {"CYMBAL", 352, false},

    {"BASS DRUM", 80, false}, {"SNARE DRUM", 124, false},
    {"CLAP", 300, true}, {"RIMSHOT", 300, false},
    {"LOW TOM", 168, false}, {"MID TOM", 212, false}, {"HIGH TOM", 256, false}
};
static_assert(sizeof(channels) / sizeof(Channel) == kit::models, "Missing front panel channel");

/// Write a value in 0..100 and return the end of the string.
char* decimal(char* out, u32 n) {
    if (n >= 100) { *out++ = '1'; n -= 100; *out++ = '0'; }
    else if (n >= 10) *out++ = char('0' + n / 10);
    *out++ = char('0' + n % 10);
    *out = 0;
    return out;
}

/// The header uses physical slot numbers. Shift replaces the sound rows.
void controls(DisplayState& state, const Input& input, Frame& frame, const kit::Model& model) {
    const char* labels[8] = {"model", "choke", "volume", "random", "", "", "", ""};
    char values[8][header_capacity] = {};
    u8 rows[2][4] = {{0,1,2,3}, {4,5,6,7}};
    if (input.shift) {
        char* title = values[0];
        for (u32 i = 0; i < 3; ++i) *title++ = model.family[i];
        *title++ = ' ';
        *title++ = model.name[0];
        *title++ = model.name[1];
        const char* const groups[] = {"off", "1", "2", "3"};
        copy(values[1], header_capacity, groups[input.choices[1] < 4 ? input.choices[1] : 0]);
        const i32 gain = input.choices[2] <= 50 ? i32(input.choices[2]) - 30 : 0;
        char* out = values[2];
        if (gain) *out++ = gain < 0 ? '-' : '+';
        out = decimal(out, u32(gain < 0 ? -gain : gain));
        *out++ = 'd';
        *out = 'B';
        *decimal(values[3], input.choices[3] <= 100 ? input.choices[3] : 0) = '%';
    } else {
        for (u32 i = 0; i < 8; ++i) {
            labels[i] = kit::accent(model.engine, i) ? "" : kit::engine_labels[model.engine][i];
            if (!labels[i][0]) continue;
            const u32 v = input.slots[i] < 0 ? 0 : u32(input.slots[i]) >> 24;
            decimal(values[i], (v * 25544 + 16384) >> 15);
        }
    }
    const bool single = input.shift || !labels[4][0];
    if (single) {
        state.header.reset();
        for (u32 i = 0; i < 4; ++i) rows[1][i] = u8(i);
    }
    page_header(state.header, input, frame, labels, values, 0, rows);
    // The device uses the authored font size for text even at a reduced
    // transform scale. Reserve a 14 px caption for the six-character model.
    text(frame, 20, 64*unit, 15*unit, unit, input.shift ? values[0] : "");
    if (input.shift) text(frame, 4, 0, 0, unit, "");
    if (single) {
        for (u32 i = 8; i < 16; ++i) text(frame, i, 0, 0, unit, "");
    }
}

/// Put the illustration below the header, preserving the aspect ratio.
void show(Frame& frame, u32 node, i32 x = 0, i32 y = 0) {
    constexpr i32 scale = 741;
    place(frame, node, 139*unit + x*scale, 47*unit + y*scale, scale, 0, Paint::keep);
}

/// Select a shared outline for a drum abbreviation.
u32 initial(char letter) {
    switch (letter) {
    case 'A': return panel::letter_A;
    case 'B': return panel::letter_B;
    case 'C': return panel::letter_C;
    case 'D': return panel::letter_D;
    case 'H': return panel::letter_H;
    case 'L': return panel::letter_L;
    case 'M': return panel::letter_M;
    case 'O': return panel::letter_O;
    case 'P': return panel::letter_P;
    case 'R': return panel::letter_R;
    case 'S': return panel::letter_S;
    case 'T': return panel::letter_T;
    case 'Y': return panel::letter_Y;
    default: return panel::letter_T;
    }
}

/// Repaint only the selected family and its movable channel components.
void artwork(Frame& frame, const kit::Model& model, const Channel& channel) {
    using namespace panel;
    const bool six = model.family[2] == '6', nine = model.family[2] == '9';
    const u32 first = six ? six_case : nine ? nine_case : eight_case;
    const u32 last = six ? six_lights : nine ? nine_lights : eight_lights;
    for (u32 n = eight_case; n < panel::count; ++n) {
        if (n >= first && n <= last) show(frame, n);
        else hide(frame, n);
    }
    const i32 x = i32(channel.x);
    if (six) {
        const bool clap = model.engine == kit::TX6CP;
        if (clap) {
            hide(frame, six_strip);
            hide(frame, six_active);
            hide(frame, six_active_ticks);
            show(frame, six_indicator, 86, 25);
        } else {
            hide(frame, six_clap);
            show(frame, six_strip, x);
            show(frame, six_active, x);
            show(frame, six_active_ticks, x);
            const bool pair = x == 225 || x == 296;
            show(frame, six_indicator, x + (pair ? (channel.alternate ? 23 : 10) : 16), 39);
        }
    } else if (nine) {
        show(frame, nine_strip, x);
        show(frame, nine_accent, x);
        const bool pair = x == 300;
        for (u32 i = 0; i < 4; ++i) {
            const bool on = pair ? i == u32(channel.alternate) : i < 3 || x < 168;
            for (u32 k = 0; k < 2; ++k) {
                const u32 id = nine_selected_0 + i*2 + k;
                if (on) show(frame, id, x);
                else hide(frame, id);
            }
        }
        if (pair) show(frame, nine_pair, x + (channel.alternate ? 20 : 0));
        else hide(frame, nine_pair);
    } else {
        show(frame, eight_strip, x);
        show(frame, eight_selected, x);
        if (channel.alternate) {
            show(frame, eight_switch, x);
            show(frame, eight_alt, x);
        } else {
            hide(frame, eight_switch);
            hide(frame, eight_alt);
        }
    }
    text(frame, 16, 15*unit, 81*unit, unit, model.family);
    const char firstLetter = model.name[0];
    const i32 offset = firstLetter == 'M' ? 56 : firstLetter == 'L' ? 42 : 49;
    place(frame, initial(firstLetter), 16*unit, 96*unit, unit, 0, Paint::keep);
    place(frame, initial(model.name[1]), (16+offset)*unit, 96*unit, unit, 0, Paint::keep);
    text(frame, 17, 16*unit, 175*unit, unit, channel.label);
    text(frame, 18, 376*unit, 150*unit, unit, six || nine ? "" : "TX-808");
    text(frame, 19, (six ? 339 : 159)*unit, (six ? 109 : 73)*unit, unit,
         six ? "TX-606" : nine ? "TX-909" : "");
}
}

static inline void display(DisplayState& state, const opxy::draw::Input& input, Frame& frame) {
    const u32 index = input.model < kit::models ? input.model : 0;
    controls(state, input, frame, kit::model[index]);
    artwork(frame, kit::model[index], channels[index]);
}
}
