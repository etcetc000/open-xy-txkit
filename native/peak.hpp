#pragma once
// The largest magnitude and the smallest sample of a block (engine.cpp's gain
// stage). native/peak.s on the device, this reference elsewhere.
#include <opxy/native.hpp>
#include <opxy/types.hpp>

extern "C" opxy::i32 txkit_native_peak(const opxy::i32* samples, unsigned count, opxy::i32* least);

namespace txkit {
// The definition: returns the largest |x| (saturated: -2^31 reads as 2^31 - 1)
// and stores the smallest x, both starting from 0, over count samples.
inline opxy::i32 peak_reference(const opxy::i32* samples, unsigned count, opxy::i32* least) {
    opxy::i32 most = 0, low = 0;
    for (unsigned i = 0; i < count; ++i) {
        const opxy::i32 x = samples[i];
        const opxy::i32 magnitude = x < 0 ? (x == -0x7fffffff - 1 ? 0x7fffffff : -x) : x;
        most = magnitude > most ? magnitude : most;
        low = x < low ? x : low;
    }
    *least = low;
    return most;
}
// count: 1..65535.
inline opxy::i32 peak(const opxy::i32* samples, unsigned count, opxy::i32* least) {
    return OPXY_NATIVE(txkit_native_peak, peak_reference)(samples, count, least);
}
}
