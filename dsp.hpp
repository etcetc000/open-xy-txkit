#pragma once
// Shared fixed-point helpers for the TX engines. The MD's DSP56300 works on
// 24-bit words (Q23) with 56-bit accumulators; the engines keep audio in Q23
// inside 32-bit integers. The Blackfin has no floating point, no divide and
// no 64-bit runtime helpers: keep audio code in 32-bit integer arithmetic.
#include <opxy/types.hpp>
#include <opxy/q31.hpp>

namespace txkit {
using opxy::i32;
using opxy::u32;
using opxy::u8;
using opxy::u16;
using opxy::i16;
using opxy::i64;

// Sign-extend a 24-bit word. constexpr: tables built from it must be constant
// initialized, since the stock loader runs no static constructors.
constexpr i32 s24(u32 x) { return i32(x << 8) >> 8; }
// Saturate to the 24-bit range, as a DSP56300 move from an accumulator does.
constexpr i32 sat24(i32 x) { return x > 0x7fffff ? 0x7fffff : x < -0x800000 ? -0x800000 : x; }
// Q23 x Q23 -> Q23, floored: the high word of a 56k `mpy` (no rounding), one
// native Q31 multiply. b must be a 24-bit value (b << 8 fits 32 bits).
inline i32 mul23(i32 a, i32 b) { return opxy::q31::multiply(a, b * 256); }
}
