#extension GL_ARB_shading_language_include:require

#if defined(GL_ES) || defined(BISMUTH_EXPANDED_VERTICES)
#define BISMUTH_VERTEX_STAGE
#endif

#include "shared.h"

//// VARIABLES TO BE TRANSFERED TO THE FRAGMENT SHADER ////
out vec2 t_texCoord;
out vec4 t_color;

#ifdef BISMUTH_EXPANDED_VERTICES
//// VERTEX ATTRIBUTES (GLES path) ////
// The culling compute shader already expanded every visible triangle into final vertices (OutVertex in shared.h),
// so this stage only reads ordinary vertex attributes: no shader storage buffers, which Mali/Adreno forbid here.
layout (location = 0) in vec2 a_position;
layout (location = 1) in vec2 a_texCoord;
layout (location = 2) in vec4 a_color;

void main() {
    gl_Position = u_mvp * vec4(a_position, 0.0, 1.0);

    t_color    = a_color;
    t_texCoord = a_texCoord;
}
#else
//// VERTEX BUFFER ////
STORAGE_BUFFER(VERTEX_BUFFER_BINDING) VertexBuffer {
    ObjectVertex u_verticies[];
};

//// MAIN FUNCTION ////
void main() {
    uint vertexIndex = u_culledTriIndicies[gl_VertexID / 3] * 3u + uint(gl_VertexID % 3);

    vec2 positionOffset = u_verticies[vertexIndex].positionOffset;
    vec2 texCoord       = u_verticies[vertexIndex].texCoord;
    uint spriteIndex    = uint(u_verticies[vertexIndex].spriteIndex);

    vec2 vertexPos = RawSprite_position[spriteIndex] + RawSprite_localTransform[spriteIndex] * positionOffset;

    gl_Position = u_mvp * vec4(vertexPos, 0.0, 1.0);

    t_color    = RawSprite_color[spriteIndex];
    t_texCoord = texCoord;
}
#endif // BISMUTH_EXPANDED_VERTICES