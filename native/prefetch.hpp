#pragma once
// Starts the cache line fills of a range (engine.cpp's hit): native/prefetch.s on
// the device, this reference elsewhere. On the BF707 the module, voices included,
// is in cached DDR, and a hit long after the last one finds its lines evicted.
#include <opxy/native.hpp>
#include <opxy/types.hpp>

extern "C" void txkit_native_prefetch(const void* p, unsigned bytes);

namespace txkit {
// The definition: no value changes (the device routine only warms the cache).
inline void prefetch_reference(const void*, unsigned) {}
// bytes: 1..65535.
inline void prefetch(const void* p, unsigned bytes) {
    OPXY_NATIVE(txkit_native_prefetch, prefetch_reference)(p, bytes);
}
}
