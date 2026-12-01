#pragma once
// Minimal stand-in for the mod's common.hpp (+ glm): only what shared.h needs to be parsed as C++.
#include <cstddef>
#include <cstdint>
using u8 = std::uint8_t; using u16 = std::uint16_t; using u32 = std::uint32_t; using i32 = std::int32_t; using u64 = std::uint64_t;
namespace glm {
struct vec2 { float x, y; };            struct vec3 { float x, y, z; };      struct vec4 { float x, y, z, w; };
struct mat2 { float m[4]; };            struct mat3 { float m[9]; };         struct mat4 { float m[16]; };
}
