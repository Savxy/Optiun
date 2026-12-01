#pragma once
#include "glenv.h"
// extra GL entry points for the render test
#define GL_TEXTURE_2D 0x0DE1
#define GL_RGBA 0x1908
#define GL_RGBA8 0x8058
#define GL_UNSIGNED_BYTE 0x1401
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_NEAREST 0x2600
#define GL_FRAMEBUFFER 0x8D40
#define GL_COLOR_ATTACHMENT0 0x8CE0
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#define GL_COLOR_BUFFER_BIT 0x4000
#define GL_BLEND 0x0BE2
#define GL_ONE 1
#define GL_ONE_MINUS_SRC_ALPHA 0x0303
#define GL_TRIANGLES 4
#define GL_DRAW_INDIRECT_BUFFER 0x8F3F
#define GL_TEXTURE0 0x84C0
#define GL_FLOAT 0x1406
#define GL_ARRAY_BUFFER 0x8892
typedef struct {
  void (*GenVertexArrays)(GLsizei, GLuint*); void (*BindVertexArray)(GLuint);
  void (*GenTextures)(GLsizei, GLuint*); void (*BindTexture)(GLenum, GLuint);
  void (*TexImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*);
  void (*TexParameteri)(GLenum, GLenum, GLint);
  void (*GenFramebuffers)(GLsizei, GLuint*); void (*BindFramebuffer)(GLenum, GLuint);
  void (*FramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint); GLenum (*CheckFramebufferStatus)(GLenum);
  void (*Viewport)(GLint, GLint, GLsizei, GLsizei); void (*ClearColor)(GLfloat, GLfloat, GLfloat, GLfloat); void (*Clear)(GLbitfield);
  void (*ReadPixels)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*);
  void (*Enable)(GLenum); void (*BlendFunc)(GLenum, GLenum);
  void (*DrawArraysIndirect)(GLenum, const void*);
  void (*MultiDrawArraysIndirect)(GLenum, const void*, GLsizei, GLsizei);
  void (*VertexAttribPointer)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*); void (*EnableVertexAttribArray)(GLuint);
  GLint (*GetUniformLocation)(GLuint, const GLchar*); void (*Uniform1i)(GLint, GLint); void (*ActiveTexture)(GLenum);
} GL2;
static int gl2_load(GL2* g) {
  memset(g, 0, sizeof *g);
#define L(n) g->n = (void*)p_eglGetProcAddress("gl" #n); if (!g->n) { fprintf(stderr, "missing gl" #n "\n"); return 0; }
  L(GenVertexArrays) L(BindVertexArray) L(GenTextures) L(BindTexture) L(TexImage2D) L(TexParameteri) L(GenFramebuffers) L(BindFramebuffer)
  L(FramebufferTexture2D) L(CheckFramebufferStatus) L(Viewport) L(ClearColor) L(Clear) L(ReadPixels) L(Enable) L(BlendFunc)
  L(DrawArraysIndirect) L(VertexAttribPointer) L(EnableVertexAttribArray) L(GetUniformLocation) L(Uniform1i) L(ActiveTexture)
#undef L
  g->MultiDrawArraysIndirect = (void*)p_eglGetProcAddress("glMultiDrawArraysIndirect");   // desktop only
  return 1;
}
