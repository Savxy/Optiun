/*
    Bismuth - Android (OpenGL ES 3.1) support helpers.

    Standalone, header-only, no dependency on Geode, GLEW or glslang.
    Everything GL related goes through the small `Api` function table, so the same code can be
    driven by eglGetProcAddress on Android and by any loader in tests.

    Build with -DBISMUTH_GLES_STANDALONE to avoid including <GLES3/gl31.h> (used by the tests).

    Contents
      1. Shader source assembly   - #include flattening + version/precision prelude (replaces
                                    GL_ARB_shading_language_include and the SPIR-V/glslang path)
      2. GL entry points          - loadApi()
      3. Capability check         - queryCapabilities(): can this GPU/driver run Bismuth at all?
      4. IndirectDrawer           - glMultiDrawArraysIndirect replacement for GLES 3.1, the VAO that GLES
                                    requires for indirect draws, and the vertex layout of the expanded
                                    vertex stream the culling compute shader writes
      5. Work group heuristics    - estimateGpuCoreCount() / recommendedWorkGroupCount()

    Why "expanded vertices": Mali (all Bifrost/Valhall) reports GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS = 0 and
    Adreno reports 4, so the desktop design (vertex shader pulling 5 SSBOs) cannot link on phones. On GLES the
    culling compute shader writes the final vertices instead and the vertex shader reads plain attributes.
*/
#pragma once

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_set>
#include <vector>

#ifdef BISMUTH_GLES_STANDALONE
typedef unsigned int  GLenum;
typedef unsigned int  GLuint;
typedef int           GLint;
typedef int           GLsizei;
typedef unsigned char GLubyte;
typedef unsigned char GLboolean;
typedef unsigned int  GLbitfield;
#else
#include <GLES3/gl31.h>
#endif

namespace bismuth::gles {

namespace enums {
    constexpr GLenum Vendor = 0x1F00, Renderer = 0x1F01, Version = 0x1F02, Extensions = 0x1F03;
    constexpr GLenum NumExtensions = 0x821D, VertexArrayBinding = 0x85B5, Triangles = 0x0004;
    constexpr GLenum MaxVertexSsboBlocks = 0x90D6, MaxComputeSsboBlocks = 0x90DB;
    constexpr GLenum MaxSsboBindings = 0x90DD, MaxComputeWorkGroupCount = 0x91BE, MaxSsboBlockSize = 0x90DE;
    constexpr GLenum ArrayBuffer = 0x8892, ArrayBufferBinding = 0x8894, Float = 0x1406;
}

// glMemoryBarrier bits to use between the culling dispatch and the indirect draws
// (GL_VERTEX_ATTRIB_ARRAY_BARRIER_BIT | GL_COMMAND_BARRIER_BIT).
constexpr GLbitfield barrierBeforeDraw = 0x00000001u | 0x00000040u;

// sizeof(OutVertex) in shared.h: position (vec2) @0, texCoord (vec2) @8, color (vec4) @16.
constexpr GLsizei outVertexSize = 32;

// What the shaders in resources/ actually need with BISMUTH_EXPANDED_VERTICES (the GLES path). Measured with
// glGetProgramInterfaceiv on the linked programs (see tests/blocks.c): compute = 12 SSBO blocks + 1 UBO,
// vertex stage = 0 SSBO blocks (plain attributes + 1 UBO), highest SSBO binding index = 15.
// (The desktop vertex-pulling design would additionally need 5 vertex-stage blocks, which no Mali has.)
struct Requirements {
    static constexpr int minMajor = 3, minMinor = 1;
    static constexpr int computeSsboBlocks = 12;
    static constexpr int ssboBindings      = 16;
};

///////////////////////////////////////////////////////////////////////////////////////////////////
// 1. Shader source assembly
///////////////////////////////////////////////////////////////////////////////////////////////////

enum class Flavor { Desktop430, ES310 };

// Returns the file contents for an include name, or nullopt if it does not exist.
using IncludeReader = std::function<std::optional<std::string>(std::string_view)>;

struct BuildResult {
    std::string source;
    std::string error; // empty on success
    bool ok() const { return error.empty(); }
};

namespace detail {

inline void skipSpace(std::string_view s, size_t& i) {
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
}

inline bool eatWord(std::string_view s, size_t& i, std::string_view w) {
    if (s.substr(i).starts_with(w)) { i += w.size(); return true; }
    return false;
}

// Matches:  #include "name"
inline std::optional<std::string_view> parseInclude(std::string_view line) {
    size_t i = 0; skipSpace(line, i);
    if (i >= line.size() || line[i] != '#') return std::nullopt;
    ++i; skipSpace(line, i);
    if (!eatWord(line, i, "include")) return std::nullopt;
    skipSpace(line, i);
    if (i >= line.size() || line[i] != '"') return std::nullopt;
    ++i;
    size_t end = line.find('"', i);
    if (end == std::string_view::npos || end == i) return std::nullopt;
    return line.substr(i, end - i);
}

// Matches:  #extension GL_ARB_shading_language_include : require   (not available in GLES)
inline bool isIncludeExtensionLine(std::string_view line) {
    size_t i = 0; skipSpace(line, i);
    if (i >= line.size() || line[i] != '#') return false;
    ++i; skipSpace(line, i);
    if (!eatWord(line, i, "extension")) return false;
    skipSpace(line, i);
    return line.substr(i).starts_with("GL_ARB_shading_language_include");
}

inline std::string normalizeNewlines(std::string_view in) {
    std::string out; out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] == '\r') { out.push_back('\n'); if (i + 1 < in.size() && in[i + 1] == '\n') ++i; }
        else out.push_back(in[i]);
    }
    return out;
}

inline bool flattenInto(std::string_view text, const IncludeReader& reader, std::unordered_set<std::string>& seen,
                        std::string& out, std::string& error) {
    std::string norm = normalizeNewlines(text);
    std::string_view rest = norm;
    bool first = true;
    while (true) {
        size_t nl = rest.find('\n');
        std::string_view line = rest.substr(0, nl);

        if (!isIncludeExtensionLine(line)) {
            if (!first) out.push_back('\n');
            first = false;
            if (auto inc = parseInclude(line)) {
                std::string name(*inc);
                if (!seen.contains(name)) {          // each header only once (they have no include guards in GLSL)
                    seen.insert(name);
                    auto content = reader(name);
                    if (!content) { error = "missing shader include: " + name; return false; }
                    if (!flattenInto(*content, reader, seen, out, error)) return false;
                }
            } else {
                out.append(line);
            }
        }
        if (nl == std::string_view::npos) break;
        rest.remove_prefix(nl + 1);
    }
    return true;
}

} // namespace detail

// Recursively expands `#include "x.h"`, drops the ARB include extension line and normalises line endings.
inline BuildResult flattenIncludes(std::string_view source, const IncludeReader& reader) {
    BuildResult r; std::unordered_set<std::string> seen;
    detail::flattenInto(source, reader, seen, r.source, r.error);
    return r;
}

// Pass as `extraDefines` to build the expanded-vertices variant on desktop GL (used by the tests). The ES310
// flavor always includes it.
inline constexpr std::string_view expandedVerticesDefine = "#define BISMUTH_EXPANDED_VERTICES\n";

inline std::string_view prelude(Flavor f) {
    switch (f) {
    case Flavor::ES310:
        // highp everywhere: the shaders were verified bit-exact against desktop GL with these defaults.
        return "#version 310 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\n#define GLSL\n#define BISMUTH_EXPANDED_VERTICES\n";
    case Flavor::Desktop430:
    default:
        return "#version 430 core\n#define GLSL\n";
    }
}

// Full source ready for glShaderSource: prelude + (optional extra defines) + flattened file.
inline BuildResult buildShaderSource(Flavor f, std::string_view fileSource, const IncludeReader& reader,
                                     std::string_view extraDefines = {}) {
    BuildResult r = flattenIncludes(fileSource, reader);
    if (!r.ok()) return r;
    std::string full(prelude(f));
    full.append(extraDefines);
    full.append(r.source);
    r.source = std::move(full);
    return r;
}

///////////////////////////////////////////////////////////////////////////////////////////////////
// 2. GL entry points
///////////////////////////////////////////////////////////////////////////////////////////////////

struct Api {
    const GLubyte* (*glGetString)(GLenum) = nullptr;
    const GLubyte* (*glGetStringi)(GLenum, GLuint) = nullptr;
    void (*glGetIntegerv)(GLenum, GLint*) = nullptr;
    void (*glGetIntegeri_v)(GLenum, GLuint, GLint*) = nullptr;
    void (*glDrawArraysIndirect)(GLenum, const void*) = nullptr;
    void (*glBindBuffer)(GLenum, GLuint) = nullptr;
    void (*glVertexAttribPointer)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*) = nullptr;
    void (*glEnableVertexAttribArray)(GLuint) = nullptr;
    void (*glGenVertexArrays)(GLsizei, GLuint*) = nullptr;
    void (*glBindVertexArray)(GLuint) = nullptr;
    void (*glDeleteVertexArrays)(GLsizei, const GLuint*) = nullptr;
    // Optional (GL_EXT_multi_draw_indirect)
    void (*glMultiDrawArraysIndirectEXT)(GLenum, const void*, GLsizei, GLsizei) = nullptr;
};

using GetProcAddress = void* (*)(const char*);

// On Android pass eglGetProcAddress. Returns false if a mandatory ES 3.1 function is missing.
inline bool loadApi(Api& api, GetProcAddress getProc) {
    auto load = [&](auto& fn, const char* name) {
        fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(getProc(name));
        return fn != nullptr;
    };
    bool ok = true;
    ok &= load(api.glGetString, "glGetString");
    ok &= load(api.glGetStringi, "glGetStringi");
    ok &= load(api.glGetIntegerv, "glGetIntegerv");
    ok &= load(api.glGetIntegeri_v, "glGetIntegeri_v");
    ok &= load(api.glDrawArraysIndirect, "glDrawArraysIndirect");
    ok &= load(api.glBindBuffer, "glBindBuffer");
    ok &= load(api.glVertexAttribPointer, "glVertexAttribPointer");
    ok &= load(api.glEnableVertexAttribArray, "glEnableVertexAttribArray");
    ok &= load(api.glGenVertexArrays, "glGenVertexArrays");
    ok &= load(api.glBindVertexArray, "glBindVertexArray");
    ok &= load(api.glDeleteVertexArrays, "glDeleteVertexArrays");
    load(api.glMultiDrawArraysIndirectEXT, "glMultiDrawArraysIndirectEXT"); // optional
    return ok;
}

///////////////////////////////////////////////////////////////////////////////////////////////////
// 3. Capability check
///////////////////////////////////////////////////////////////////////////////////////////////////

struct Capabilities {
    int major = 0, minor = 0;
    int maxVertexSsboBlocks = 0; // informational only: the GLES path needs none (Mali reports 0, Adreno 4)
    int maxComputeSsboBlocks = 0, maxSsboBindings = 0, maxComputeWorkGroupCountX = 0;
    long long maxSsboBlockSize = 0; // bytes; bounds the expanded vertex buffer
    // Most triangles the expanded vertex buffer can hold (3 vertices per triangle). If a level has more
    // triangles than this, Bismuth must stay disabled for that level (or split the buffer).
    long long maxTrianglesInOutputBuffer() const { return maxSsboBlockSize / (3LL * outVertexSize); }
    bool multiDrawIndirect = false; // GL_EXT_multi_draw_indirect present *and* its entry point resolved
    std::string renderer, vendor, version;
    bool usable = false;
    std::string problem; // human readable reason when !usable
};

namespace detail {
inline bool parseVersion(std::string_view v, int& major, int& minor) {
    constexpr std::string_view es = "OpenGL ES ";
    if (v.starts_with(es)) v.remove_prefix(es.size());
    const char* p = v.data(); const char* end = v.data() + v.size();
    auto r1 = std::from_chars(p, end, major);
    if (r1.ec != std::errc() || r1.ptr == end || *r1.ptr != '.') return false;
    auto r2 = std::from_chars(r1.ptr + 1, end, minor);
    return r2.ec == std::errc();
}
inline std::string str(const GLubyte* s) { return s ? reinterpret_cast<const char*>(s) : std::string(); }
}

// Needs a current GL context. Never throws; on failure `usable` is false and `problem` says why.
inline Capabilities queryCapabilities(const Api& api) {
    Capabilities c;
    c.version  = detail::str(api.glGetString(enums::Version));
    c.renderer = detail::str(api.glGetString(enums::Renderer));
    c.vendor   = detail::str(api.glGetString(enums::Vendor));
    if (c.version.empty()) { c.problem = "no current OpenGL context"; return c; }
    if (!detail::parseVersion(c.version, c.major, c.minor)) { c.problem = "unrecognised GL_VERSION string: " + c.version; return c; }

    api.glGetIntegerv(enums::MaxVertexSsboBlocks, &c.maxVertexSsboBlocks);
    api.glGetIntegerv(enums::MaxComputeSsboBlocks, &c.maxComputeSsboBlocks);
    api.glGetIntegerv(enums::MaxSsboBindings, &c.maxSsboBindings);
    api.glGetIntegeri_v(enums::MaxComputeWorkGroupCount, 0, &c.maxComputeWorkGroupCountX);
    GLint blockSize = 0; api.glGetIntegerv(enums::MaxSsboBlockSize, &blockSize); c.maxSsboBlockSize = blockSize;

    GLint n = 0; api.glGetIntegerv(enums::NumExtensions, &n);
    for (GLint i = 0; i < n && api.glGetStringi; ++i)
        if (detail::str(api.glGetStringi(enums::Extensions, static_cast<GLuint>(i))) == "GL_EXT_multi_draw_indirect")
            c.multiDrawIndirect = (api.glMultiDrawArraysIndirectEXT != nullptr);

    auto need = [&](bool ok, std::string msg) { if (!ok && c.problem.empty()) c.problem = std::move(msg); };
    need(c.major > Requirements::minMajor || (c.major == Requirements::minMajor && c.minor >= Requirements::minMinor),
         "OpenGL ES 3.1 or newer is required (this context reports " + c.version + ")");
    need(c.maxComputeSsboBlocks >= Requirements::computeSsboBlocks,
         "GPU allows only " + std::to_string(c.maxComputeSsboBlocks) + " compute shader storage blocks, Bismuth needs " + std::to_string(Requirements::computeSsboBlocks));
    need(c.maxSsboBindings >= Requirements::ssboBindings,
         "GPU has only " + std::to_string(c.maxSsboBindings) + " shader storage binding points, Bismuth needs " + std::to_string(Requirements::ssboBindings));
    c.usable = c.problem.empty();
    return c;
}

///////////////////////////////////////////////////////////////////////////////////////////////////
// 4. glMultiDrawArraysIndirect replacement
///////////////////////////////////////////////////////////////////////////////////////////////////

// GLES 3.1 has glDrawArraysIndirect but not glMultiDrawArraysIndirect (only through GL_EXT_multi_draw_indirect).
// Also, GLES 3.1 raises INVALID_OPERATION for indirect draws while the default VAO (0) is bound, and desktop
// core profiles do the same, so an empty VAO is bound for the duration of the draw and then restored.
//
// Usage:  drawer.setExpandedVertexBuffer(outVertexBuffer);          // once (and whenever the buffer is recreated)
//         ... dispatch the culling shader ...
//         glMemoryBarrier(bismuth::gles::barrierBeforeDraw);
//         glBindBuffer(GL_DRAW_INDIRECT_BUFFER, drawCommandBuffer);
//         drawer.drawTriangles(commandCount);
// The buffer holds `commandCount` tightly packed { count, instanceCount, first, baseInstance } structs.
// baseInstance MUST be 0 on GLES 3.1 (it is "reservedMustBeZero" there).
class IndirectDrawer {
public:
    IndirectDrawer(const Api& api, bool preferMultiDrawExt) : m_api(api), m_useExt(preferMultiDrawExt && api.glMultiDrawArraysIndirectEXT) {}
    IndirectDrawer(const IndirectDrawer&) = delete;
    IndirectDrawer& operator=(const IndirectDrawer&) = delete;
    ~IndirectDrawer() { if (m_vao) m_api.glDeleteVertexArrays(1, &m_vao); } // needs the GL context to be current

    bool usingMultiDrawExt() const { return m_useExt; }

    // Makes `vbo` (the buffer the culling compute shader writes OutVertex records into) the vertex source of this
    // drawer: attribute 0 = position (vec2), 1 = texCoord (vec2), 2 = color (vec4), stride outVertexSize.
    // These match the `layout(location = N) in` declarations of objectDrawing.vert. Previous VAO / array buffer
    // bindings are restored.
    void setExpandedVertexBuffer(GLuint vbo) {
        GLint previousVao = 0, previousBuffer = 0;
        m_api.glGetIntegerv(enums::VertexArrayBinding, &previousVao);
        m_api.glGetIntegerv(enums::ArrayBufferBinding, &previousBuffer);
        if (!m_vao) m_api.glGenVertexArrays(1, &m_vao);
        m_api.glBindVertexArray(m_vao);
        m_api.glBindBuffer(enums::ArrayBuffer, vbo);

        auto offset = [](uintptr_t o) { return reinterpret_cast<const void*>(o); };
        m_api.glVertexAttribPointer(0, 2, enums::Float, 0, outVertexSize, offset(0));
        m_api.glVertexAttribPointer(1, 2, enums::Float, 0, outVertexSize, offset(8));
        m_api.glVertexAttribPointer(2, 4, enums::Float, 0, outVertexSize, offset(16));
        m_api.glEnableVertexAttribArray(0);
        m_api.glEnableVertexAttribArray(1);
        m_api.glEnableVertexAttribArray(2);

        m_api.glBindBuffer(enums::ArrayBuffer, static_cast<GLuint>(previousBuffer));
        m_api.glBindVertexArray(static_cast<GLuint>(previousVao));
    }

    void drawTriangles(GLsizei commandCount) {
        if (commandCount <= 0) return;
        GLint previous = 0;
        m_api.glGetIntegerv(enums::VertexArrayBinding, &previous);
        if (!m_vao) m_api.glGenVertexArrays(1, &m_vao);
        m_api.glBindVertexArray(m_vao);

        if (m_useExt) {
            m_api.glMultiDrawArraysIndirectEXT(enums::Triangles, nullptr, commandCount, 0);
        } else {
            for (GLsizei i = 0; i < commandCount; ++i)
                m_api.glDrawArraysIndirect(enums::Triangles, reinterpret_cast<const void*>(static_cast<uintptr_t>(i) * kCommandSize));
        }
        m_api.glBindVertexArray(static_cast<GLuint>(previous));
    }

private:
    static constexpr uintptr_t kCommandSize = 4 * sizeof(uint32_t);
    Api m_api; bool m_useExt; GLuint m_vao = 0;
};

///////////////////////////////////////////////////////////////////////////////////////////////////
// 5. Work group heuristics (HEURISTIC: tune on a real device with the `gpu_core_count` setting)
///////////////////////////////////////////////////////////////////////////////////////////////////

// The desktop build asks OpenCL/NVIDIA for the CUDA core count (FP32 lanes). Nothing equivalent exists on
// Android, so this only recognises Mali's "MPn"/"MCn" suffix (n shader cores) and multiplies by the FP32 lanes
// per core of the architecture. Returns 0 when unknown.
//   Mali-G52 (e.g. Helio G85, "Mali-G52 MC2" with 2 execution engines per core): 2 EE x 8 lanes = 16
//   Mali-G71 / G72:            3 EE x 4 lanes = 12        Mali-G76: 3 EE x 8 lanes = 24
//   Valhall and newer (G57, G77, G78, G710, ...): 2 EE x 16 lanes = 32
inline int estimateGpuCoreCount(std::string_view renderer) {
    if (renderer.find("Mali") == std::string_view::npos) return 0;
    // exact model match: "G71" must not match inside "G710" (a Valhall GPU)
    auto isModel = [&](std::string_view model) {
        for (size_t pos = renderer.find(model); pos != std::string_view::npos; pos = renderer.find(model, pos + 1)) {
            size_t end = pos + model.size();
            if (end >= renderer.size() || renderer[end] < '0' || renderer[end] > '9') return true;
        }
        return false;
    };
    int lanesPerCore = 32;
    if (isModel("G52")) lanesPerCore = 16;
    else if (isModel("G71") || isModel("G72")) lanesPerCore = 12;
    else if (isModel("G76")) lanesPerCore = 24;
    for (std::string_view tag : {std::string_view("MP"), std::string_view("MC")}) {
        size_t pos = renderer.rfind(tag);
        if (pos == std::string_view::npos) continue;
        int cores = 0; const char* b = renderer.data() + pos + 2; const char* e = renderer.data() + renderer.size();
        if (std::from_chars(b, e, cores).ec == std::errc() && cores > 0) return cores * lanesPerCore;
    }
    return 0;
}

// The desktop renderer uses 2.5x the GPU core count work groups and issues ONE indirect draw command per work
// group. Without GL_EXT_multi_draw_indirect that becomes one GL call per work group, so the count is capped.
inline int recommendedWorkGroupCount(const Capabilities& caps, int userCoreCount) {
    constexpr int kUnknownCores = 256;
    constexpr int kMaxWithoutMultiDraw = 128;
    int cores = userCoreCount > 0 ? userCoreCount : estimateGpuCoreCount(caps.renderer);
    if (cores <= 0) cores = kUnknownCores;
    int groups = cores * 5 / 2;
    if (!caps.multiDrawIndirect) groups = std::min(groups, kMaxWithoutMultiDraw);
    if (caps.maxComputeWorkGroupCountX > 0) groups = std::min(groups, caps.maxComputeWorkGroupCountX);
    return std::max(groups, 1);
}

} // namespace bismuth::gles
