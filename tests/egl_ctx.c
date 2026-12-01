#include "glenv.h"
static GLEnv g_env;
int egl_create(int es, int major, int minor) { return gl_env_create(&g_env, es, major, minor); }
void* egl_get_proc(const char* n) { return p_eglGetProcAddress(n); }
