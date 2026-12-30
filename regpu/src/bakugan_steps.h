#pragma once
#include <cstdint>
// regpu::Host::blendConstants, see bakugan_steps.cpp.
bool BakuganBlendConstants(uint64_t vs, uint64_t ps, const uint8_t* from, const uint8_t* to, float t, uint8_t* out);
