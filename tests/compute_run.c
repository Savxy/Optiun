#include "glenv.h"
// usage: compute_run <es|gl> <comp file> <datadir> <outdir> [exp]
//   default: vertex-pulling design (outputs: draw commands, triangle indices, RawSprite_* buffers)
//   exp:     expanded vertices (outputs: draw commands, OutVertex stream in binding 9)
static void* slurp(const char* p, size_t* n) { FILE* f = fopen(p, "rb"); if (!f) return NULL; fseek(f, 0, SEEK_END); *n = ftell(f); fseek(f, 0, SEEK_SET); void* b = malloc(*n + 1); if (fread(b, 1, *n, f) != *n) return NULL; ((char*)b)[*n] = 0; fclose(f); return b; }
int main(int argc, char** argv) {
  if (argc < 5) { fprintf(stderr, "usage: compute_run <es|gl> comp datadir outdir [exp]\n"); return 2; }
  int es = !strcmp(argv[1], "es"); const char *comp = argv[2], *dd = argv[3], *od = argv[4]; int exp = argc > 5 && !strcmp(argv[5], "exp");
  GLEnv e; if (!gl_env_create(&e, es, es ? 3 : 4, es ? 1 : 3)) return 2;
  size_t n; char* src = slurp(comp, &n); if (!src) { fprintf(stderr, "no shader\n"); return 2; }
  GLuint s = e.gl.CreateShader(GL_COMPUTE_SHADER); e.gl.ShaderSource(s, 1, (const GLchar* const*)&src, NULL); e.gl.CompileShader(s);
  GLint ok; e.gl.GetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) { char log[8192]; e.gl.GetShaderInfoLog(s, sizeof log, NULL, log); fprintf(stderr, "compile fail:\n%s\n", log); return 3; }
  GLuint p = e.gl.CreateProgram(); e.gl.AttachShader(p, s); e.gl.LinkProgram(p); e.gl.GetProgramiv(p, GL_LINK_STATUS, &ok);
  if (!ok) { char log[8192]; e.gl.GetProgramInfoLog(p, sizeof log, NULL, log); fprintf(stderr, "link fail:\n%s\n", log); return 3; }
  static const int pull_binds[] = {0,1,2,3,4,5,6,7,9,10,11,12,13,14,15};
  static const int exp_binds[]  = {0,1,2,3,4,5,6,7,8,9,10,11,15};
  const int* binds = exp ? exp_binds : pull_binds; unsigned nb = exp ? sizeof exp_binds / sizeof *exp_binds : sizeof pull_binds / sizeof *pull_binds;
  GLuint bufs[16] = {0}; size_t sizes[16] = {0};
  for (unsigned i = 0; i < nb; i++) {
    int b = binds[i]; char path[512];
    if (exp && b == 9) snprintf(path, sizeof path, "%s/b9x.bin", dd); else snprintf(path, sizeof path, "%s/b%d.bin", dd, b);
    size_t sz; void* data = slurp(path, &sz); if (!data) { fprintf(stderr, "missing %s\n", path); return 2; }
    GLenum tgt = (b == 3) ? GL_UNIFORM_BUFFER : GL_SHADER_STORAGE_BUFFER;
    e.gl.GenBuffers(1, &bufs[b]); e.gl.BindBuffer(tgt, bufs[b]); e.gl.BufferData(tgt, (GLsizeiptr)sz, data, GL_DYNAMIC_DRAW);
    e.gl.BindBufferBase(tgt, b, bufs[b]); sizes[b] = sz; free(data);
  }
  char mp[512]; snprintf(mp, sizeof mp, "%s/meta.txt", dd); size_t mn; char* meta = slurp(mp, &mn); int W = atoi(meta);
  e.gl.UseProgram(p); e.gl.DispatchCompute(W, 1, 1); e.gl.MemoryBarrier(GL_ALL_BARRIER_BITS); e.gl.Finish();
  GLenum err = e.gl.GetError(); if (err) { fprintf(stderr, "GL error 0x%x\n", err); return 4; }
  static const int pull_outs[] = {6, 9, 12, 13, 14}; static const int exp_outs[] = {6, 9};
  const int* outs = exp ? exp_outs : pull_outs; unsigned no = exp ? 2 : 5;
  for (unsigned i = 0; i < no; i++) {
    int b = outs[i]; e.gl.BindBuffer(GL_SHADER_STORAGE_BUFFER, bufs[b]);
    void* m = e.gl.MapBufferRange(GL_SHADER_STORAGE_BUFFER, 0, (GLsizeiptr)sizes[b], GL_MAP_READ_BIT);
    if (!m) { fprintf(stderr, "map fail %d\n", b); return 5; }
    char path[512]; snprintf(path, sizeof path, "%s/o%d.bin", od, b); FILE* f = fopen(path, "wb"); fwrite(m, 1, sizes[b], f); fclose(f);
    e.gl.UnmapBuffer(GL_SHADER_STORAGE_BUFFER);
  }
  return 0;
}
