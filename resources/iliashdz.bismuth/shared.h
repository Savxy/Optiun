/*
    This header file is shared between the shaders and
    the actual c++ source code of the mod.

    The 'GLSL' macro variable is only present in the
    shader code and can be used to disinguish
*/

#ifdef __cplusplus
#pragma once

#include <common.hpp>
#include <renderer/SAOBuffer.hpp>

#define CREATE_ALIGNED_STRUCT(Name_, Base_, Align_) \
    struct alignas(Align_) Name_ : public Base_ { \
        Name_() = default; \
        Name_(const Base_& v) : Base_(v) {} \
    };

CREATE_ALIGNED_STRUCT(std430vec2, glm::vec2, 8)
CREATE_ALIGNED_STRUCT(std430vec3, glm::vec3, 16)
CREATE_ALIGNED_STRUCT(std430vec4, glm::vec4, 16)
CREATE_ALIGNED_STRUCT(std430mat2, glm::mat2, 8)
CREATE_ALIGNED_STRUCT(std430mat3, glm::mat3, 16)
CREATE_ALIGNED_STRUCT(std430mat4, glm::mat4, 16)

// Set the correct std430 alignments
#define vec2 std430vec2
#define vec3 std430vec3
#define vec4 std430vec4
#define mat2 std430mat2
#define mat3 std430mat3
#define mat4 std430mat4
#define bool unsigned int
#define uint unsigned int

struct alignas(4) RGBA { u8 r, g, b, a; };

// In GLSL, these defines are set by the renderer
#define GROUP_ID_LIMIT     0
#define TOTAL_OBJECT_COUNT 0

#define GLSL_ONLY(D)
#define CPP_ONLY(D) D

#define UNIFORM_BUFFER(_BINDING) struct
#define STORAGE_BUFFER(_BINDING) struct

#else // GLSL

#define SPRITE_SHEET_GAME_1   0
#define SPRITE_SHEET_GAME_2   1
#define SPRITE_SHEET_TEXT     2
#define SPRITE_SHEET_FIRE     3
#define SPRITE_SHEET_SPECIAL  4
#define SPRITE_SHEET_GLOW     5
#define SPRITE_SHEET_PIXEL    6
#define SPRITE_SHEET_UNK      7
#define SPRITE_SHEET_PARTICLE 8

#define RGBA uint
#define BitmapThing uint

const float PI = 3.1415926535897932384626433832795;

vec2 rotatePointAroundOrigin(vec2 point, float angleInRadians) {
    float rotSin = sin(angleInRadians);
    float rotCos = cos(angleInRadians);

    return vec2(
        point.x * rotCos - point.y * rotSin,
        point.x * rotSin + point.y * rotCos
    );
}

mat2 rotationMatrix(float angleInRadians) {
    float s = sin(angleInRadians);
    float c = cos(angleInRadians);

    return mat2(
         c, s,
        -s, c
    );
}

mat2 scaleMatrix(vec2 scale) {
    return mat2(
        scale.x, 0,
        0, scale.y
    );
}

#ifdef GL_ES
// GLSL ES declares unpackUnorm4x8() and unpackHalf2x16() as returning *mediump*, which is fp16 on most
// mobile GPUs, and every expression built from that value is then evaluated in fp16 as well.
// These highp versions keep the results identical to desktop GL on every GPU.
highp vec4 bismuth_unpackUnorm4x8(highp uint p) {
    return vec4(float(p & 0xffu), float((p >> 8) & 0xffu), float((p >> 16) & 0xffu), float(p >> 24)) / 255.0;
}

highp vec2 bismuth_unpackHalf2x16(highp uint p) {
    highp vec2 v = unpackHalf2x16(p); // every half value is exactly representable, the problem is only what is done next
    return v;
}
#else
#define bismuth_unpackUnorm4x8(P) unpackUnorm4x8(P)
#define bismuth_unpackHalf2x16(P) unpackHalf2x16(P)
#endif

#define BITMAP_GET(B, I) ( ( (B)[(I) >> 5] >> ((I) & 0x1f) ) & 1 )

#define GET_LOW16(V)  ( (V)       & 0xffff )
#define GET_HIGH16(V) ( (V >> 16) & 0xffff )

#define GLSL_ONLY(D) D
#define CPP_ONLY(D)

#define UNIFORM_BUFFER(BindingId_) layout (std140, binding = BindingId_) uniform
#define STORAGE_BUFFER(BindingId_) layout (std430, binding = BindingId_) buffer

#ifndef GL_ES // GLSL ES forbids token pasting (##), even inside an unused #define
#define _SAO_VARS_AS_BUFFERS(BufferName_, Binding_, Type_, Name_) \
    layout (std430, binding = Binding_) buffer Buffer_##BufferName_##_##Name_ { \
        Type_ BufferName_##_##Name_[]; \
    };

#define SAO_BUFFER(Vars_, Name_) \
    Vars_(Name_, _SAO_VARS_AS_BUFFERS)
#endif

#endif // GLSL

#include "hsv.h"

////////////////////////////////////////////////////
//// UNIFORM BUFFERS AND SHADER STORAGE BUFFERS ////
////////////////////////////////////////////////////

#define COLOR_CHANNEL_BUFFER_BINDING 0
#define GROUP_STATE_BUFFER_BINDING   1
#define OBJECT_INFO_BUFFER_BINDING   2
#define GAME_STATE_BUFFER_BINDING    3
#define INPUT_SPRITE_BUFFER_BINDING  4
#define WORK_GROUP_BUFFER_BINDING    5
#define DRAW_COMMAND_BUFFER_BINDING  6
#define SPRITE_REMAP_BUFFER_BINDING  7
#define VERTEX_BUFFER_BINDING        8
#define CULLED_TRI_INDEX_BUFFER      9

#define PRE_CULLED_SPRITE(B, M) \
    M(B, 10, vec2, startPosition) \
    M(B, 11, uint, groupCombinationIndex)

#define RAW_SPRITE(B, M) \
    M(B, 12, vec4, color) \
    M(B, 13, vec2, position) \
    M(B, 14, mat2, localTransform)
    
#define PULSE_ENTRY_BUFFER_BINDING 15

#if defined(GLSL) && defined(GL_ES)
// GLSL ES does not allow token pasting (##), so SAO_BUFFER cannot be used there.
// These are the exact declarations SAO_BUFFER(...) expands to on desktop GL.
// KEEP IN SYNC with PRE_CULLED_SPRITE and RAW_SPRITE above.
#ifndef BISMUTH_EXPANDED_VERTICES // per-sprite data is only needed by the vertex-pulling path
layout (std430, binding = 12) buffer Buffer_RawSprite_color          { vec4 RawSprite_color[]; };
layout (std430, binding = 13) buffer Buffer_RawSprite_position       { vec2 RawSprite_position[]; };
layout (std430, binding = 14) buffer Buffer_RawSprite_localTransform { mat2 RawSprite_localTransform[]; };
#endif

#ifndef BISMUTH_VERTEX_STAGE
layout (std430, binding = 10) buffer Buffer_PreCulledSprite_startPosition         { vec2 PreCulledSprite_startPosition[]; };
layout (std430, binding = 11) buffer Buffer_PreCulledSprite_groupCombinationIndex { uint PreCulledSprite_groupCombinationIndex[]; };
#endif
#else
#ifndef BISMUTH_EXPANDED_VERTICES
SAO_BUFFER(RAW_SPRITE, RawSprite)
#endif
#ifndef BISMUTH_VERTEX_STAGE
SAO_BUFFER(PRE_CULLED_SPRITE, PreCulledSprite)
#endif
#endif

struct ObjectVertex {
    vec2 positionOffset;
    vec2 texCoord;
    int  spriteIndex;
};

/*
    BISMUTH_EXPANDED_VERTICES (the GLES path, always enabled on Android)

    Mali and Adreno drivers cannot read shader storage buffers in the vertex stage
    (GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS is 0 on Mali, 4 on Adreno), so the vertex shader cannot pull
    its data from SSBOs as it does on desktop. Instead the culling compute shader writes the final
    vertices (3 per visible triangle) into this buffer, which is then drawn as an ordinary vertex buffer.

    Vertex attribute layout when drawn:  position @0 (vec2), texCoord @8 (vec2), color @16 (vec4), stride 32.
    The buffer takes binding 9, the slot of the triangle index buffer it replaces. It needs
    3 * sizeof(OutVertex) bytes for every triangle that can be output (same capacity rule as before).
*/
struct OutVertex {
    vec2 position;
    vec2 texCoord;
    vec4 color;
};

#ifdef BISMUTH_EXPANDED_VERTICES
#ifndef BISMUTH_VERTEX_STAGE
STORAGE_BUFFER(CULLED_TRI_INDEX_BUFFER) OutVertexBuffer {
    OutVertex u_outVertices[];
};

// the compute shader reads the static mesh vertices itself now
STORAGE_BUFFER(VERTEX_BUFFER_BINDING) VertexBuffer {
    ObjectVertex u_verticies[];
};
#endif
#else
STORAGE_BUFFER(CULLED_TRI_INDEX_BUFFER) CulledTriIndexBuffer {
    uint u_culledTriIndicies[];
};
#endif

// The ES vertex stage defines BISMUTH_VERTEX_STAGE (see objectDrawing.vert) so that it only declares the
// buffers it really reads. GLES drivers may count *declared* SSBO blocks against GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS
// (which can be as low as 0 on ES 3.1), so declaring the 13 shared blocks there would be a needless risk.
#ifndef BISMUTH_VERTEX_STAGE
#include "colorChannelBuffer.h"
#include "groupStateBuffer.h"
#include "objectInfoBuffer.h"
#endif
#include "gameStateBuffer.h"
#include "rawSpriteBuffer.h"
#ifndef BISMUTH_VERTEX_STAGE
#include "inputSpriteBuffer.h"
#include "workGroupBuffer.h"
#include "pulseEntryBuffer.h"
#endif

/*
    This is the structure of the draw command to
    be executed by glMultiDrawArraysIndirect
*/
struct DrawCommand {
    uint count;
    uint instanceCount;
    uint first;
    uint baseInstance;
};

#ifndef GLSL
// Remove the changed alignments
#undef vec2
#undef vec3
#undef vec4
#undef mat2
#undef mat3
#undef mat4
#undef bool
#undef uint
#undef HSV
#undef UNIFORM_BUFFER
#undef STORAGE_BUFFER
#endif