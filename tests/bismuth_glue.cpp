// C glue so the C test harness can drive bismuth::gles::IndirectDrawer (the real header code) in a real GLES context.
#define BISMUTH_GLES_STANDALONE
#include "BismuthGLES.hpp"
#include <memory>
extern "C" void* egl_get_proc(const char*);
namespace { bismuth::gles::Api g_api; std::unique_ptr<bismuth::gles::IndirectDrawer> g_drawer; }
extern "C" void bismuth_drawer_init(int preferExt) { bismuth::gles::loadApi(g_api, egl_get_proc); g_drawer = std::make_unique<bismuth::gles::IndirectDrawer>(g_api, preferExt != 0); }
extern "C" void bismuth_drawer_set_vbo(unsigned vbo) { g_drawer->setExpandedVertexBuffer(vbo); }
extern "C" int  bismuth_drawer_draw(int n) { g_drawer->drawTriangles(n); return g_drawer->usingMultiDrawExt() ? 2 : 0; } // 2 = EXT path, 0 = loop
extern "C" void bismuth_drawer_shutdown() { g_drawer.reset(); }
