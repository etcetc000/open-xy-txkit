#pragma once
#include <opxy/draw.hpp>
#include <opxy/page_header.hpp>
#include "kit.h"
#include "panel.h"

namespace txkit {
using opxy::i32;
using opxy::u32;
using opxy::u8;
using Frame = opxy::draw::Frame<0, 0, panel::count, 21, 1>;
struct DisplayState { opxy::draw::PageHeader header; };
}
