// Does the C++ side of shared.h (which the mod's C++ code includes) still compile, and is the layout the GLES path relies on right?
#include <shared.h>
#include <cstddef>
static_assert(sizeof(ObjectVertex) == 24, "std430 stride of ObjectVertex");
#ifdef CHECK_OUTVERTEX
static_assert(sizeof(OutVertex) == 32, "OutVertex must be 32 bytes: it is the vertex attribute stride");
static_assert(offsetof(OutVertex, position) == 0 && offsetof(OutVertex, texCoord) == 8 && offsetof(OutVertex, color) == 16, "attribute offsets 0 / 8 / 16");
static_assert(sizeof(DrawCommand) == 16, "indirect draw command stride");
#endif
int main() { return 0; }
