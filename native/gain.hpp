#pragma once
// The output gain of an unsaturated block (engine.cpp's gain stage).
// native/gain.s on the device, this reference elsewhere.
#include <opxy/native.hpp>
#include <opxy/q31.hpp>
#include <opxy/types.hpp>

extern "C" void txkit_native_gain(opxy::i32* samples, unsigned count, opxy::i32 gain);

namespace txkit {
// The definition: with gain = 256 high + low, each sample x becomes x * high
// (32 bits, wrapping) plus floor(x * low / 2^8), one Q31 multiply by low * 2^23,
// wrapping. That is floor(x * gain / 2^8) whenever |x| * gain < 2^39.
inline void gain_reference(opxy::i32* samples, unsigned count, opxy::i32 gain) {
    const opxy::u32 high = static_cast<opxy::u32>(gain >> 8);
    const opxy::i32 low = (gain & 255) << 23;
    for (unsigned i = 0; i < count; ++i) {
        const opxy::i32 x = samples[i];
        samples[i] = static_cast<opxy::i32>(static_cast<opxy::u32>(x) * high +
                                            static_cast<opxy::u32>(opxy::q31::multiply(x, low)));
    }
}
// count: an even number, 6..131070; gain: 0..2^23 - 1.
inline void apply_gain(opxy::i32* samples, unsigned count, opxy::i32 gain) {
    OPXY_NATIVE(txkit_native_gain, gain_reference)(samples, count, gain);
}
}
