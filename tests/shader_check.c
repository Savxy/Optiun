#include "glenv.h"
// usage: shader_check <es|gl> <stage>=<file> [<stage>=<file> ...]   stage: vert|frag|comp
static char* slurp(const char* p) { FILE* f = fopen(p, "rb"); if (!f) return NULL; fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET); char* b = malloc(n + 1); fread(b, 1, n, f); b[n] = 0; fclose(f); return b; }
int main(int argc, char** argv) {
  int es = !strcmp(argv[1], "es");
  GLEnv e; if (!gl_env_create(&e, es, es ? 3 : 4, es ? 1 : 3)) return 2;
  GLuint prog = e.gl.CreateProgram(); int ok = 1;
  for (int i = 2; i < argc; i++) {
    char* eq = strchr(argv[i], '='); *eq = 0; const char* st = argv[i]; const char* file = eq + 1;
    GLenum t = !strcmp(st, "vert") ? GL_VERTEX_SHADER : !strcmp(st, "frag") ? GL_FRAGMENT_SHADER : GL_COMPUTE_SHADER;
    char* src = slurp(file); if (!src) { printf("cannot read %s\n", file); return 2; }
    GLuint s = e.gl.CreateShader(t); e.gl.ShaderSource(s, 1, (const GLchar* const*)&src, NULL); e.gl.CompileShader(s);
    GLint st_ok; e.gl.GetShaderiv(s, GL_COMPILE_STATUS, &st_ok);
    if (!st_ok) { char log[8192]; e.gl.GetShaderInfoLog(s, sizeof log, NULL, log); printf("COMPILE FAIL %s:\n%s\n", file, log); ok = 0; }
    e.gl.AttachShader(prog, s);
  }
  if (ok) {
    e.gl.LinkProgram(prog); GLint lk; e.gl.GetProgramiv(prog, GL_LINK_STATUS, &lk);
    if (!lk) { char log[8192]; e.gl.GetProgramInfoLog(prog, sizeof log, NULL, log); printf("LINK FAIL:\n%s\n", log); ok = 0; }
  }
  if (ok) printf("OK\n");
  return ok ? 0 : 1;
}
