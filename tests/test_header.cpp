#define BISMUTH_GLES_STANDALONE
#include "BismuthGLES.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
extern "C" int egl_create(int es, int major, int minor);
extern "C" void* egl_get_proc(const char*);
using namespace bismuth::gles;
namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(cond, name) do { bool ok_ = (cond); printf("  [%s] %s\n", ok_ ? "PASS" : "FAIL", name); if (!ok_) ++failures; } while (0)

static std::optional<std::string> readFile(const fs::path& p) {
    std::ifstream f(p, std::ios::binary); if (!f) return std::nullopt;
    std::stringstream ss; ss << f.rdbuf(); return ss.str();
}

// ---- fake driver for the capability tests ----
struct Fake { const char* version; int vtx, comp, bind, wgx; bool ext; int blockSize; };
static Fake g_fake;
static const GLubyte* fakeGetString(GLenum e) { return e == enums::Version ? (const GLubyte*)g_fake.version : e == enums::Renderer ? (const GLubyte*)"Fake GPU" : (const GLubyte*)"Fake"; }
static const GLubyte* fakeGetStringi(GLenum, GLuint i) { return (i == 1 && g_fake.ext) ? (const GLubyte*)"GL_EXT_multi_draw_indirect" : (const GLubyte*)"GL_OES_something"; }
static void fakeGetIntegerv(GLenum e, GLint* v) {
    *v = e == enums::MaxVertexSsboBlocks ? g_fake.vtx : e == enums::MaxComputeSsboBlocks ? g_fake.comp : e == enums::MaxSsboBindings ? g_fake.bind
       : e == enums::MaxSsboBlockSize ? g_fake.blockSize : e == enums::NumExtensions ? 2 : 0;
}
static void fakeGetIntegeri_v(GLenum, GLuint, GLint* v) { *v = g_fake.wgx; }
static void fakeMulti(GLenum, const void*, GLsizei, GLsizei) {}
static Capabilities fakeCaps(Fake f) {
    g_fake = f; Api a; a.glGetString = fakeGetString; a.glGetStringi = fakeGetStringi; a.glGetIntegerv = fakeGetIntegerv; a.glGetIntegeri_v = fakeGetIntegeri_v;
    if (f.ext) a.glMultiDrawArraysIndirectEXT = fakeMulti;
    return queryCapabilities(a);
}

int main(int argc, char** argv) {
    if (argc < 5) { fprintf(stderr, "usage: test_header <resdir> <expected_es_dir> <expected_gl_dir> <expected_gl_exp_dir>\n"); return 2; }
    fs::path res = argv[1], expEs = argv[2], expGl = argv[3], expGlExp = argv[4];

    printf("1. shader assembly vs reference flattener (flatten.py)\n");
    IncludeReader reader = [&](std::string_view n) { return readFile(res / std::string(n)); };
    int compared = 0, mismatches = 0;
    for (auto& ent : fs::directory_iterator(res)) {
        auto ext = ent.path().extension().string();
        if (ext != ".vert" && ext != ".frag" && ext != ".comp") continue;
        auto src = readFile(ent.path());
        struct Case { Flavor f; std::string_view defs; fs::path dir; };
        for (auto c : {Case{Flavor::ES310, {}, expEs}, Case{Flavor::Desktop430, {}, expGl}, Case{Flavor::Desktop430, expandedVerticesDefine, expGlExp}}) {
            auto r = buildShaderSource(c.f, *src, reader, c.defs);
            auto ref = readFile(c.dir / ent.path().filename());
            ++compared;
            if (!r.ok() || !ref || r.source != *ref) { ++mismatches; printf("    mismatch: %s (%s)\n", ent.path().filename().c_str(), r.error.c_str()); }
        }
    }
    CHECK(compared > 0 && mismatches == 0, ("byte-identical to reference for " + std::to_string(compared) + " shader variants").c_str());
    {
        auto es = buildShaderSource(Flavor::ES310, "void main(){}\n", reader);
        CHECK(es.ok() && es.source.starts_with("#version 310 es\n") && es.source.find("#define BISMUTH_EXPANDED_VERTICES") != std::string::npos, "ES prelude: #version 310 es + expanded vertices enabled");
        auto r = buildShaderSource(Flavor::ES310, "#include \"nope.h\"\nvoid main(){}\n", reader);
        CHECK(!r.ok() && r.error.find("nope.h") != std::string::npos, "missing include reports an error");
        IncludeReader mem = [](std::string_view n) -> std::optional<std::string> { if (n == "a.h") return std::string("#include \"b.h\"\nA\n"); if (n == "b.h") return std::string("#include \"a.h\"\nB\n"); return std::nullopt; };
        auto c = buildShaderSource(Flavor::ES310, "#include \"a.h\"\nmain\n", mem);
        CHECK(c.ok(), "circular includes terminate (each file expanded once)");
        auto crlf = flattenIncludes("#extension GL_ARB_shading_language_include:require\r\n  #  include \"b.h\"\r\nx", mem);
        CHECK(crlf.ok() && crlf.source.find('\r') == std::string::npos && crlf.source.find("GL_ARB") == std::string::npos, "CRLF normalised, ARB include extension dropped");
    }

    printf("2. capability check with simulated GPUs\n");
    {
        constexpr int k128MB = 134217728;
        auto adreno = fakeCaps({"OpenGL ES 3.2 V@530.41", 4, 24, 24, 65535, true, k128MB});
        CHECK(adreno.usable && adreno.multiDrawIndirect && adreno.major == 3 && adreno.minor == 2, "Adreno-style limits (4 vertex SSBO blocks) accepted, multi-draw ext detected");
        auto mali = fakeCaps({"OpenGL ES 3.2 v1.r38p1", 0, 24, 16, 65535, false, k128MB});
        CHECK(mali.usable && !mali.multiDrawIndirect, "Mali-style limits (0 vertex SSBO blocks) accepted: the GLES path needs none");
        CHECK(fakeCaps({"OpenGL ES 3.1 Mesa", 0, 12, 16, 65535, false, k128MB}).usable, "exact minimum (12 compute blocks, 16 bindings) accepted");
        CHECK(mali.maxTrianglesInOutputBuffer() == 1398101, "128 MB block -> 1 398 101 triangles fit in the expanded vertex buffer");
        CHECK(!fakeCaps({"OpenGL ES 3.0 Vendor", 0, 24, 24, 65535, false, k128MB}).usable, "ES 3.0 is rejected");
        auto spec = fakeCaps({"OpenGL ES 3.1", 0, 4, 4, 65535, false, k128MB});
        CHECK(!spec.usable && spec.problem.find("compute") != std::string::npos, "ES 3.1 spec-minimum limits (4 blocks) are rejected with a clear reason");
        CHECK(!fakeCaps({"OpenGL ES 3.2", 0, 10, 24, 65535, false, k128MB}).usable, "10 compute blocks is rejected");
        CHECK(!fakeCaps({"OpenGL ES 3.2", 0, 24, 8, 65535, false, k128MB}).usable, "only 8 SSBO binding points is rejected");
        CHECK(!fakeCaps({"", 0, 24, 24, 65535, false, k128MB}).usable, "no context is rejected without crashing");
    }

    printf("3. work group heuristics\n");
    {
        CHECK(estimateGpuCoreCount("Mali-G52 MC2") == 32, "Mali-G52 MC2 (Helio G85) -> 2 cores x 16 lanes = 32");
        CHECK(estimateGpuCoreCount("Mali-G78 MP20") == 640, "Mali-G78 MP20 -> 640 lanes");
        CHECK(estimateGpuCoreCount("Mali-G710 MC10") == 320, "Mali-G710 MC10 -> 320 lanes");
        CHECK(estimateGpuCoreCount("Mali-G76 MP12") == 288 && estimateGpuCoreCount("Mali-G72 MP3") == 36, "Mali-G76 MP12 -> 288, Mali-G72 MP3 -> 36");
        CHECK(estimateGpuCoreCount("Mali-G720-Immortalis MC12") == 384 && estimateGpuCoreCount("Mali-G71 MP8") == 96, "G720 is not mistaken for G72, G710 not for G71");
        CHECK(estimateGpuCoreCount("Adreno (TM) 740") == 0 && estimateGpuCoreCount("llvmpipe") == 0, "unknown GPUs report 0");
        Capabilities g52; g52.renderer = "Mali-G52 MC2"; g52.multiDrawIndirect = false; g52.maxComputeWorkGroupCountX = 65535;
        CHECK(recommendedWorkGroupCount(g52, 0) == 80, "Mali-G52 MC2: 2.5 x 32 = 80 work groups (80 draw calls without multi-draw)");
        Capabilities c; c.renderer = "Mali-G78 MP20"; c.multiDrawIndirect = true; c.maxComputeWorkGroupCountX = 65535;
        CHECK(recommendedWorkGroupCount(c, 0) == 1600, "2.5 x 640 = 1600 groups with multi-draw");
        c.multiDrawIndirect = false;
        CHECK(recommendedWorkGroupCount(c, 0) == 128, "capped at 128 without multi-draw (one GL call per group)");
        c.multiDrawIndirect = true; c.renderer = "Adreno (TM) 740";
        CHECK(recommendedWorkGroupCount(c, 0) == 640, "unknown GPU falls back to 256 cores -> 640 groups");
        CHECK(recommendedWorkGroupCount(c, 2000) == 5000, "user setting `gpu_core_count` wins");
        c.maxComputeWorkGroupCountX = 1000; CHECK(recommendedWorkGroupCount(c, 20000) == 1000, "never exceeds GL_MAX_COMPUTE_WORK_GROUP_COUNT");
    }

    printf("4. real GLES 3.1 context (Mesa llvmpipe)\n");
    {
        bool ctx = egl_create(1, 3, 1) != 0; CHECK(ctx, "ES 3.1 context created");
        Api api; bool loaded = ctx && loadApi(api, egl_get_proc); CHECK(loaded, "all mandatory entry points resolved");
        if (loaded) {
            Capabilities c = queryCapabilities(api);
            printf("    %s | %s\n    vertex SSBO %d, compute SSBO %d, bindings %d, groupsX %d, block size %lld, multi-draw ext: %s\n", c.version.c_str(), c.renderer.c_str(),
                   c.maxVertexSsboBlocks, c.maxComputeSsboBlocks, c.maxSsboBindings, c.maxComputeWorkGroupCountX, c.maxSsboBlockSize, c.multiDrawIndirect ? "yes" : "no");
            CHECK(c.usable, ("capabilities accepted" + (c.usable ? std::string() : (": " + c.problem))).c_str());

            // setExpandedVertexBuffer must leave the caller's VAO / array buffer bindings untouched
            using GenBuffers = void (*)(GLsizei, GLuint*);
            auto genBuffers = reinterpret_cast<GenBuffers>(egl_get_proc("glGenBuffers"));
            GLuint vaoA = 0, bufA = 0, vbo = 0;
            api.glGenVertexArrays(1, &vaoA); genBuffers(1, &bufA); genBuffers(1, &vbo);
            api.glBindVertexArray(vaoA); api.glBindBuffer(enums::ArrayBuffer, bufA);
            { IndirectDrawer d(api, false); d.setExpandedVertexBuffer(vbo); }
            GLint vaoNow = -1, bufNow = -1;
            api.glGetIntegerv(enums::VertexArrayBinding, &vaoNow); api.glGetIntegerv(enums::ArrayBufferBinding, &bufNow);
            CHECK(static_cast<GLuint>(vaoNow) == vaoA && static_cast<GLuint>(bufNow) == bufA, "setExpandedVertexBuffer restores the caller's VAO and array buffer");
        }
    }
    printf("\n%s (%d failure%s)\n", failures ? "SOME TESTS FAILED" : "ALL TESTS PASSED", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
