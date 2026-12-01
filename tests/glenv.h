// Minimal EGL + GL declarations (no dev headers installed in this sandbox)
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>

typedef void* EGLDisplay; typedef void* EGLConfig; typedef void* EGLContext; typedef void* EGLSurface;
typedef int32_t EGLint; typedef unsigned int EGLBoolean; typedef unsigned int EGLenum;
#define EGL_NONE 0x3038
#define EGL_RENDERABLE_TYPE 0x3040
#define EGL_OPENGL_ES3_BIT 0x0040
#define EGL_OPENGL_BIT 0x0008
#define EGL_OPENGL_ES_API 0x30A0
#define EGL_OPENGL_API 0x30A2
#define EGL_CONTEXT_MAJOR_VERSION 0x3098
#define EGL_CONTEXT_MINOR_VERSION 0x30FB
#define EGL_CONTEXT_OPENGL_PROFILE_MASK 0x30FD
#define EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT 0x1
#define EGL_PLATFORM_SURFACELESS_MESA 0x31DD

typedef unsigned int GLenum; typedef unsigned int GLuint; typedef int GLint; typedef int GLsizei;
typedef unsigned char GLubyte; typedef unsigned int GLbitfield; typedef char GLchar; typedef float GLfloat;
typedef intptr_t GLsizeiptr; typedef intptr_t GLintptr; typedef unsigned char GLboolean;
#define GL_VERSION 0x1F02
#define GL_RENDERER 0x1F01
#define GL_SHADING_LANGUAGE_VERSION 0x8B8C
#define GL_VERTEX_SHADER 0x8B31
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_COMPUTE_SHADER 0x91B9
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_INFO_LOG_LENGTH 0x8B84
#define GL_SHADER_STORAGE_BUFFER 0x90D2
#define GL_UNIFORM_BUFFER 0x8A11
#define GL_DYNAMIC_DRAW 0x88E8
#define GL_MAP_READ_BIT 0x0001
#define GL_SHADER_STORAGE_BARRIER_BIT 0x2000
#define GL_ALL_BARRIER_BITS 0xFFFFFFFF
#define GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS 0x90D6
#define GL_MAX_FRAGMENT_SHADER_STORAGE_BLOCKS 0x90DA
#define GL_MAX_COMPUTE_SHADER_STORAGE_BLOCKS 0x90DB
#define GL_MAX_COMBINED_SHADER_STORAGE_BLOCKS 0x90DC
#define GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS 0x90DD
#define GL_MAX_SHADER_STORAGE_BLOCK_SIZE 0x90DE
#define GL_MAX_UNIFORM_BUFFER_BINDINGS 0x8A2F
#define GL_MAX_COMPUTE_WORK_GROUP_INVOCATIONS 0x90EB

typedef struct {
  const GLubyte* (*GetString)(GLenum);
  void (*GetIntegerv)(GLenum, GLint*);
  GLuint (*CreateShader)(GLenum);
  void (*ShaderSource)(GLuint, GLsizei, const GLchar* const*, const GLint*);
  void (*CompileShader)(GLuint);
  void (*GetShaderiv)(GLuint, GLenum, GLint*);
  void (*GetShaderInfoLog)(GLuint, GLsizei, GLsizei*, GLchar*);
  GLuint (*CreateProgram)(void);
  void (*AttachShader)(GLuint, GLuint);
  void (*LinkProgram)(GLuint);
  void (*GetProgramiv)(GLuint, GLenum, GLint*);
  void (*GetProgramInfoLog)(GLuint, GLsizei, GLsizei*, GLchar*);
  void (*UseProgram)(GLuint);
  void (*GenBuffers)(GLsizei, GLuint*);
  void (*BindBuffer)(GLenum, GLuint);
  void (*BufferData)(GLenum, GLsizeiptr, const void*, GLenum);
  void (*BindBufferBase)(GLenum, GLuint, GLuint);
  void (*DispatchCompute)(GLuint, GLuint, GLuint);
  void (*MemoryBarrier)(GLbitfield);
  void* (*MapBufferRange)(GLenum, GLintptr, GLsizeiptr, GLbitfield);
  GLboolean (*UnmapBuffer)(GLenum);
  void (*Finish)(void);
  GLenum (*GetError)(void);
} GLFuncs;

typedef struct { EGLDisplay dpy; EGLContext ctx; GLFuncs gl; int is_es; } GLEnv;

static void* (*p_eglGetProcAddress)(const char*);
static EGLDisplay (*p_eglGetPlatformDisplayEXT)(EGLenum, void*, const EGLint*);
static EGLBoolean (*p_eglInitialize)(EGLDisplay, EGLint*, EGLint*);
static EGLBoolean (*p_eglBindAPI)(EGLenum);
static EGLBoolean (*p_eglChooseConfig)(EGLDisplay, const EGLint*, EGLConfig*, EGLint, EGLint*);
static EGLContext (*p_eglCreateContext)(EGLDisplay, EGLConfig, EGLContext, const EGLint*);
static EGLBoolean (*p_eglMakeCurrent)(EGLDisplay, EGLSurface, EGLSurface, EGLContext);
static EGLint (*p_eglGetError)(void);

static int gl_env_create(GLEnv* e, int es, int major, int minor) {
  static void* egl = NULL;
  if (!egl) {
    egl = dlopen("libEGL.so.1", RTLD_NOW | RTLD_GLOBAL);
    if (!egl) { fprintf(stderr, "no libEGL\n"); return 0; }
    p_eglGetProcAddress = dlsym(egl, "eglGetProcAddress");
    p_eglInitialize = dlsym(egl, "eglInitialize");
    p_eglBindAPI = dlsym(egl, "eglBindAPI");
    p_eglChooseConfig = dlsym(egl, "eglChooseConfig");
    p_eglCreateContext = dlsym(egl, "eglCreateContext");
    p_eglMakeCurrent = dlsym(egl, "eglMakeCurrent");
    p_eglGetError = dlsym(egl, "eglGetError");
    p_eglGetPlatformDisplayEXT = p_eglGetProcAddress("eglGetPlatformDisplayEXT");
  }
  memset(e, 0, sizeof(*e)); e->is_es = es;
  e->dpy = p_eglGetPlatformDisplayEXT(EGL_PLATFORM_SURFACELESS_MESA, NULL, NULL);
  EGLint maj, min;
  if (!e->dpy || !p_eglInitialize(e->dpy, &maj, &min)) { fprintf(stderr, "eglInitialize failed 0x%x\n", p_eglGetError()); return 0; }
  p_eglBindAPI(es ? EGL_OPENGL_ES_API : EGL_OPENGL_API);
  EGLint cattr[] = { 0x3033 /*EGL_SURFACE_TYPE*/, 0x0001 /*EGL_PBUFFER_BIT*/, EGL_RENDERABLE_TYPE, es ? EGL_OPENGL_ES3_BIT : EGL_OPENGL_BIT, EGL_NONE };
  EGLConfig cfg; EGLint n = 0;
  if (!p_eglChooseConfig(e->dpy, cattr, &cfg, 1, &n) || n < 1) { fprintf(stderr, "no config 0x%x\n", p_eglGetError()); return 0; }
  EGLint xattr[] = { EGL_CONTEXT_MAJOR_VERSION, major, EGL_CONTEXT_MINOR_VERSION, minor,
                     EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE };
  EGLint xattr_es[] = { EGL_CONTEXT_MAJOR_VERSION, major, EGL_CONTEXT_MINOR_VERSION, minor, EGL_NONE };
  e->ctx = p_eglCreateContext(e->dpy, cfg, NULL, es ? xattr_es : xattr);
  if (!e->ctx) { fprintf(stderr, "createContext failed 0x%x\n", p_eglGetError()); return 0; }
  if (!p_eglMakeCurrent(e->dpy, NULL, NULL, e->ctx)) { fprintf(stderr, "makeCurrent failed 0x%x\n", p_eglGetError()); return 0; }
#define LOAD(n) e->gl.n = (void*)p_eglGetProcAddress("gl" #n); if (!e->gl.n) { fprintf(stderr, "missing gl" #n "\n"); return 0; }
  LOAD(GetString) LOAD(GetIntegerv) LOAD(CreateShader) LOAD(ShaderSource) LOAD(CompileShader) LOAD(GetShaderiv)
  LOAD(GetShaderInfoLog) LOAD(CreateProgram) LOAD(AttachShader) LOAD(LinkProgram) LOAD(GetProgramiv) LOAD(GetProgramInfoLog)
  LOAD(UseProgram) LOAD(GenBuffers) LOAD(BindBuffer) LOAD(BufferData) LOAD(BindBufferBase) LOAD(DispatchCompute)
  LOAD(MemoryBarrier) LOAD(MapBufferRange) LOAD(UnmapBuffer) LOAD(Finish) LOAD(GetError)
#undef LOAD
  return 1;
}
