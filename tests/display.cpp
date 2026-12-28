// Exercise transitions on one retained frame, including sparse kits and Shift.
#include "../display.cpp"
#include <cstdio>
#include <cstring>
using namespace txkit;
using namespace opxy::draw;

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "model %u line %d: %s\n", in.model, __LINE__, #c); return 1; } } while (0)

int main() {
    Input in = {};
    DisplayState state = {};
    txkit::Frame frame = {};
    display_reset(state);
    in.reduced_motion = 1;
    for (in.model = 0; in.model < kit::models; ++in.model) {
        const auto& m = kit::model[in.model];
        const bool six = m.family[2] == '6', nine = m.family[2] == '9';
        in.shift = 0;
        for (unsigned j = 0; j < 8; ++j) in.slots[j] = j % 2 ? 0x7fffffff : 0;
        for (unsigned page = 0; page < 2; ++page) {
            for (unsigned i = 0; i < 4; ++i) in.shown[i] = i + 4*page;
            display(state, in, frame);
            CHECK(valid(frame));
            CHECK(!std::strcmp(frame.texts[16].chars, m.family));
            CHECK(frame.texts[17].chars[0] && !frame.texts[20].chars[0]);
            auto visible = [&](unsigned n) { return frame.nodes[n].x < 480*unit; };
            CHECK(visible(panel::six_panel) == six);
            CHECK(visible(panel::nine_panel) == nine);
            CHECK(visible(panel::eight_panel) == (!six && !nine));
            CHECK(visible(panel::eight_alt) == ((in.model >= 15 && in.model <= 17) || in.model == 19 || in.model == 20));
            unsigned letters = 0;
            for (unsigned i = panel::six_lights+1; i < panel::count; ++i) letters += visible(i);
            CHECK(letters == 2);
            for (unsigned i = 0; i < 2; ++i) {
                CHECK(std::strchr("ABCDHLMOPRSTY", m.name[i]));
                CHECK(visible(initial(m.name[i])));
            }
            const bool second = page && kit::engine_labels[m.engine][4][0] && !kit::accent(m.engine, 4);
            CHECK(frame.nodes[0].y == (second ? 18 : 0)*unit);
            for (unsigned i = 0; i < 8; ++i) {
                const unsigned slot = ((i >= 4) != second ? 8 : 0) + i%4;
                const bool present = kit::engine_labels[m.engine][i][0] && !kit::accent(m.engine, i);
                CHECK(bool(frame.texts[slot].chars[0]) == present);
                CHECK(!std::strcmp(frame.texts[slot+4].chars, present ? (i%2 ? "99" : "0") : ""));
            }
        }
        in.shift = 1;
        in.choices[1] = 3;
        in.choices[2] = 0;
        in.choices[3] = 100;
        display(state, in, frame);
        CHECK(valid(frame) && frame.nodes[0].y == 0);
        CHECK(!frame.texts[4].chars[0] && !std::strcmp(frame.texts[20].chars+4,m.name));
        CHECK(!std::strcmp(frame.texts[5].chars,"3"));
        CHECK(!std::strcmp(frame.texts[6].chars,"-30dB"));
        CHECK(!std::strcmp(frame.texts[7].chars,"100%"));
        for (unsigned i = 8; i < 16; ++i) CHECK(!frame.texts[i].chars[0]);
    }
    in.shift = 0;
    in.reduced_motion = 0;
    in.elapsed = 16;
    in.model = 8;
    display_reset(state);
    for (unsigned j = 0; j < 32; ++j) {
        for (unsigned i = 0; i < 4; ++i) in.shown[i] = i + ((j%5) ? 4 : 0);
        display(state, in, frame);
        CHECK(valid(frame));
    }
    in.model = 999;
    display(state, in, frame);
    CHECK(valid(frame) && !std::strcmp(frame.texts[16].chars,"TX6"));
    std::puts("31 model displays, paging, Shift and retained transitions passed");
}
