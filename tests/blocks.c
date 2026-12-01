#include "glenv.h"
#define GL_SHADER_STORAGE_BLOCK 0x92E6
#define GL_UNIFORM_BLOCK 0x92E2
#define GL_ACTIVE_RESOURCES 0x92F5
static char* slurp(const char* p) { FILE* f = fopen(p, "rb"); fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET); char* b = malloc(n + 1); if (fread(b, 1, n, f) != (size_t)n) exit(2); b[n] = 0; fclose(f); return b; }
int main(int argc, char** argv) {
  GLEnv e; if (!gl_env_create(&e, 1, 3, 1)) return 2;
  void (*GetProgramInterfaceiv)(GLuint, GLenum, GLenum, GLint*) = (void*)p_eglGetProcAddress("glGetProgramInterfaceiv");
  for (int k = 1; k + 1 <= argc - 1 || k == 1; ) {
    const char* label = argv[k]; GLuint prog = e.gl.CreateProgram(); int i = k + 1;
    for (; i < argc && strchr(argv[i], '='); i++) {
      char* eq = strchr(argv[i], '='); *eq = 0; GLenum t = !strcmp(argv[i], "vert") ? GL_VERTEX_SHADER : !strcmp(argv[i], "frag") ? GL_FRAGMENT_SHADER : GL_COMPUTE_SHADER;
      char* src = slurp(eq + 1); GLuint s = e.gl.CreateShader(t); e.gl.ShaderSource(s, 1, (const GLchar* const*)&src, NULL); e.gl.CompileShader(s); e.gl.AttachShader(prog, s);
    }
    e.gl.LinkProgram(prog); GLint ssbo = -1, ubo = -1;
    GetProgramInterfaceiv(prog, GL_SHADER_STORAGE_BLOCK, GL_ACTIVE_RESOURCES, &ssbo); GetProgramInterfaceiv(prog, GL_UNIFORM_BLOCK, GL_ACTIVE_RESOURCES, &ubo);
    printf("%-28s active SSBO blocks: %2d   active UBO blocks: %d\n", label, ssbo, ubo);
    k = i; if (k >= argc) break;
  }
  return 0;
}
