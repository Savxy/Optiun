#include "glenv2.h"
// usage: render_run <es|gl> <mode> <shaderdir> <datadir> <out.rgba>
//   mode: multi | loop | hdr | hdrext        vertex pulling (the original desktop design)
//         xmulti | xloop | xhdr | xhdrext    expanded vertices (the GLES design: no SSBO in the vertex stage)
//         multi/loop: draw calls made by this harness;  hdr/hdrext: bismuth::gles::IndirectDrawer (hdrext prefers GL_EXT_multi_draw_indirect)
extern void bismuth_drawer_init(int preferExt);
extern void bismuth_drawer_set_vbo(unsigned vbo);
extern int  bismuth_drawer_draw(int n);
extern void bismuth_drawer_shutdown(void);
void* egl_get_proc(const char* n) { return p_eglGetProcAddress(n); }
#define WIDTH 570
#define HEIGHT 320
static void* slurp(const char* p, size_t* n) { FILE* f = fopen(p, "rb"); if (!f) return NULL; fseek(f, 0, SEEK_END); *n = ftell(f); fseek(f, 0, SEEK_SET); void* b = malloc(*n + 1); if (fread(b, 1, *n, f) != *n) return NULL; ((char*)b)[*n] = 0; fclose(f); return b; }
static GLEnv e; static GL2 g;
static GLuint mkshader(GLenum t, const char* path) {
  size_t n; char* src = slurp(path, &n); if (!src) { fprintf(stderr, "cannot read %s\n", path); exit(2); }
  GLuint s = e.gl.CreateShader(t); e.gl.ShaderSource(s, 1, (const GLchar* const*)&src, NULL); e.gl.CompileShader(s);
  GLint ok; e.gl.GetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) { char log[8192]; e.gl.GetShaderInfoLog(s, sizeof log, NULL, log); fprintf(stderr, "compile fail %s:\n%s\n", path, log); exit(3); }
  return s;
}
static GLuint mkprog(GLuint a, GLuint b) {
  GLuint p = e.gl.CreateProgram(); e.gl.AttachShader(p, a); if (b) e.gl.AttachShader(p, b); e.gl.LinkProgram(p);
  GLint ok; e.gl.GetProgramiv(p, GL_LINK_STATUS, &ok);
  if (!ok) { char log[8192]; e.gl.GetProgramInfoLog(p, sizeof log, NULL, log); fprintf(stderr, "link fail:\n%s\n", log); exit(3); }
  return p;
}
int main(int argc, char** argv) {
  int es = !strcmp(argv[1], "es"); const char* m = argv[2]; const char *sd = argv[3], *dd = argv[4], *outp = argv[5];
  int expanded = (m[0] == 'x'); if (expanded) m++;
  int kind = !strcmp(m, "multi") ? 0 : !strcmp(m, "loop") ? 1 : !strcmp(m, "hdr") ? 2 : 3;   // 3 = hdrext
  if (!gl_env_create(&e, es, es ? 3 : 4, es ? 1 : 3) || !gl2_load(&g)) return 2;
  if (kind == 0 && !g.MultiDrawArraysIndirect) { fprintf(stderr, "multi-draw not available here\n"); return 6; }
  char path[600];
  snprintf(path, sizeof path, "%s/objectCulling.comp", sd); GLuint comp = mkprog(mkshader(GL_COMPUTE_SHADER, path), 0);
  snprintf(path, sizeof path, "%s/objectDrawing.vert", sd); GLuint vs = mkshader(GL_VERTEX_SHADER, path);
  snprintf(path, sizeof path, "%s/objectDrawing.frag", sd); GLuint fs = mkshader(GL_FRAGMENT_SHADER, path);
  GLuint draw = mkprog(vs, fs);
  GLuint bufs[16] = {0};
  for (int b = 0; b <= 15; b++) {
    if (expanded && b >= 12 && b <= 14) continue;                 // RawSprite_* do not exist in the expanded design
    if (b == 9 && expanded) snprintf(path, sizeof path, "%s/b9x.bin", dd); else snprintf(path, sizeof path, "%s/b%d.bin", dd, b);
    size_t sz; void* data = slurp(path, &sz); if (!data) { fprintf(stderr, "missing %s\n", path); return 2; }
    GLenum tgt = (b == 3) ? GL_UNIFORM_BUFFER : GL_SHADER_STORAGE_BUFFER;
    e.gl.GenBuffers(1, &bufs[b]); e.gl.BindBuffer(tgt, bufs[b]); e.gl.BufferData(tgt, (GLsizeiptr)sz, data, GL_DYNAMIC_DRAW); e.gl.BindBufferBase(tgt, b, bufs[b]); free(data);
  }
  snprintf(path, sizeof path, "%s/meta.txt", dd); size_t mn; int W = atoi(slurp(path, &mn));
  // pass 1: culling compute
  e.gl.UseProgram(comp); e.gl.DispatchCompute(W, 1, 1); e.gl.MemoryBarrier(GL_ALL_BARRIER_BITS);
  // render target + sprite atlas
  GLuint tex, fbo, atlas, vao = 0;
  g.GenTextures(1, &tex); g.BindTexture(GL_TEXTURE_2D, tex); g.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, WIDTH, HEIGHT, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
  g.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); g.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  g.GenFramebuffers(1, &fbo); g.BindFramebuffer(GL_FRAMEBUFFER, fbo); g.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
  if (g.CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { fprintf(stderr, "fbo incomplete\n"); return 7; }
  g.Viewport(0, 0, WIDTH, HEIGHT); g.ClearColor(0.1f, 0.2f, 0.3f, 1.0f); g.Clear(GL_COLOR_BUFFER_BIT);
  snprintf(path, sizeof path, "%s/atlas.bin", dd); size_t an; void* atl = slurp(path, &an);
  g.GenTextures(1, &atlas); g.ActiveTexture(GL_TEXTURE0); g.BindTexture(GL_TEXTURE_2D, atlas); g.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, atl);
  g.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); g.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  // vertex source. An (empty or attribute) VAO is mandatory for indirect draws in GLES 3.1 and in a core profile.
  if (kind <= 1) {
    g.GenVertexArrays(1, &vao); g.BindVertexArray(vao);
    if (expanded) {
      e.gl.BindBuffer(GL_ARRAY_BUFFER, bufs[9]);
      g.VertexAttribPointer(0, 2, GL_FLOAT, 0, 32, (const void*)0);  g.EnableVertexAttribArray(0);
      g.VertexAttribPointer(1, 2, GL_FLOAT, 0, 32, (const void*)8);  g.EnableVertexAttribArray(1);
      g.VertexAttribPointer(2, 4, GL_FLOAT, 0, 32, (const void*)16); g.EnableVertexAttribArray(2);
    }
  } else {
    bismuth_drawer_init(kind == 3);                               // header code owns the VAO
    if (expanded) bismuth_drawer_set_vbo(bufs[9]);
  }
  // pass 2: indirect draw
  e.gl.UseProgram(draw); g.Uniform1i(g.GetUniformLocation(draw, "u_spriteSheetTexture"), 0);
  g.Enable(GL_BLEND); g.BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  e.gl.BindBuffer(GL_DRAW_INDIRECT_BUFFER, bufs[6]);
  if (kind == 0) g.MultiDrawArraysIndirect(GL_TRIANGLES, (const void*)0, W, 0);
  else if (kind == 1) { for (int i = 0; i < W; i++) g.DrawArraysIndirect(GL_TRIANGLES, (const void*)(uintptr_t)(i * 16)); }
  else { int r = bismuth_drawer_draw(W); fprintf(stderr, "IndirectDrawer path: %s\n", r == 2 ? "GL_EXT_multi_draw_indirect" : "glDrawArraysIndirect loop"); }
  e.gl.Finish(); GLenum err = e.gl.GetError(); if (err) { fprintf(stderr, "GL error 0x%x\n", err); return 4; }
  unsigned char* px = malloc(WIDTH * HEIGHT * 4); g.ReadPixels(0, 0, WIDTH, HEIGHT, GL_RGBA, GL_UNSIGNED_BYTE, px);
  FILE* f = fopen(outp, "wb"); fwrite(px, 1, WIDTH * HEIGHT * 4, f); fclose(f);
  if (kind >= 2) bismuth_drawer_shutdown();
  return 0;
}
