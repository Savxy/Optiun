#!/bin/bash
# Reproduces every validation of this kit from scratch.
# Needs: gcc, g++ (C++20), python3 + numpy, Mesa with EGL/GLES + llvmpipe (software rasteriser; NO GPU needed).
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; KIT="$HERE/.."; B="$HERE/build"
rm -rf "$B"; mkdir -p "$B"; cd "$B"
export LIBGL_ALWAYS_SOFTWARE=1
FAILS=0
pass() { echo "  [PASS] $1"; }
fail() { echo "  [FAIL] $1"; FAILS=$((FAILS+1)); }

echo "== 0. building the test tools"
gcc -O1 -I"$HERE" -o shader_check "$HERE/shader_check.c" -ldl 2>/dev/null &&
gcc -O1 -I"$HERE" -o compute_run  "$HERE/compute_run.c"  -ldl 2>/dev/null &&
gcc -O1 -I"$HERE" -o blocks       "$HERE/blocks.c"       -ldl 2>/dev/null &&
gcc -O1 -I"$HERE" -c "$HERE/render_run.c" -o render_run.o 2>/dev/null &&
g++ -std=c++20 -O1 -I"$KIT/src/android" -c "$HERE/bismuth_glue.cpp" -o bismuth_glue.o &&
g++ render_run.o bismuth_glue.o -o render_run -ldl &&
gcc -I"$HERE" -c "$HERE/egl_ctx.c" -o egl_ctx.o 2>/dev/null &&
g++ -std=c++20 -Wall -Wextra -I"$KIT/src/android" -c "$HERE/test_header.cpp" -o test_header.o &&
g++ egl_ctx.o test_header.o -o test_header -ldl || { echo "tool build failed"; exit 2; }
echo "  done"

# ported tree = original files + the files this kit changes
cp -r "$HERE/original_shaders" port_res; cp "$KIT/resources/iliashdz.bismuth/"* port_res/
python3 "$HERE/flatten.py" gl      "$HERE/original_shaders" out/orig_gl     >/dev/null   # original desktop shaders (reference)
python3 "$HERE/flatten.py" gl      port_res out/port_gl      >/dev/null                  # ported, desktop, vertex pulling
python3 "$HERE/flatten.py" gl_exp  port_res out/port_gl_exp  >/dev/null                  # ported, desktop, expanded vertices
python3 "$HERE/flatten.py" es_pull port_res out/port_es_pull >/dev/null                  # ported, GLES, vertex pulling (needs vertex SSBOs: no Mali/Adreno)
python3 "$HERE/flatten.py" es      port_res out/port_es      >/dev/null                  # ported, GLES, expanded vertices  <-- the Android path
sed 's/float result;/float result = 0.0;/' out/orig_gl/objectCulling.comp > out/orig_gl/objectCulling_fixed.comp

echo; echo "== 1. every shader program compiles + links (desktop GL 4.3 and GLES 3.1 contexts)"
for v in "port_gl:gl" "port_gl_exp:gl" "port_es_pull:es" "port_es:es"; do IFS=: read -r name m <<< "$v"; d=out/$name
  for p in "comp=$d/objectCulling.comp" "vert=$d/objectDrawing.vert frag=$d/objectDrawing.frag" "vert=$d/basic.vert frag=$d/basic.frag" \
           "vert=$d/fullscreen.vert frag=$d/overdrawView.frag" "vert=$d/fullscreen.vert frag=$d/differenceMode.frag"; do
    if ./shader_check $m $p >/dev/null 2>&1; then pass "[$name] $p"; else fail "[$name] $p"; ./shader_check $m $p | head -5; fi
  done
done

echo; echo "== 2. hardware requirements (active storage blocks in the linked GLES 3.1 programs)"
echo "  Android path (expanded vertices):"
./blocks "    objectCulling (compute)" comp=out/port_es/objectCulling.comp "    objectDrawing (vertex stage)" vert=out/port_es/objectDrawing.vert frag=out/port_es/objectDrawing.frag
echo "  desktop design on ES (vertex pulling) for comparison - needs vertex-stage SSBOs, which Mali (0) and Adreno (4) cannot give:"
./blocks "    objectCulling (compute)" comp=out/port_es_pull/objectCulling.comp "    objectDrawing (vertex stage)" vert=out/port_es_pull/objectDrawing.vert frag=out/port_es_pull/objectDrawing.frag
V=$(./blocks "x" vert=out/port_es/objectDrawing.vert frag=out/port_es/objectDrawing.frag | sed -n 's/.*SSBO blocks: *\([0-9]*\).*/\1/p')
if [ "$V" = "0" ]; then pass "the Android vertex stage declares no shader storage blocks"; else fail "vertex stage still declares $V SSBO blocks"; fi

echo; echo "== 3a. compute shader, vertex-pulling design: original desktop vs ported desktop vs ported GLES (bit-exact)"
python3 "$HERE/gen_data.py" data >/dev/null
for scen in $(ls data); do
  for v in "orig_gl:gl:out/orig_gl/objectCulling.comp:" "origfix_gl:gl:out/orig_gl/objectCulling_fixed.comp:" "port_gl:gl:out/port_gl/objectCulling.comp:" "port_es_pull:es:out/port_es_pull/objectCulling.comp:" \
           "port_gl_exp:gl:out/port_gl_exp/objectCulling.comp:exp" "port_es:es:out/port_es/objectCulling.comp:exp"; do
    IFS=: read -r name mode file xp <<< "$v"; mkdir -p runs/$name/$scen
    ./compute_run $mode $file data/$scen runs/$name/$scen $xp || echo "RUN FAILED: $name $scen"
  done
done
if python3 "$HERE/compare.py"; then pass "pulling-design outputs identical"; else fail "pulling-design outputs differ"; fi

echo; echo "== 3b. compute shader, expanded-vertices design (Android): vertex stream vs an independent numpy reconstruction"
if python3 "$HERE/compare_expanded.py"; then pass "expanded vertex stream correct and identical on desktop GL and GLES"; else fail "expanded vertex stream mismatch"; fi

echo; echo "== 4. full pipeline: compute -> indirect draw -> vertex/fragment, compared pixel by pixel (570x320, 46k triangles)"
python3 "$HERE/gen_render_scene.py" data_render >/dev/null; mkdir -p img
./render_run gl multi    out/orig_gl      data_render img/ref.rgba         || fail "reference render"
./render_run gl multi    out/port_gl      data_render img/gl_multi.rgba    || fail "ported desktop render"
./render_run es loop     out/port_es_pull data_render img/es_pull_loop.rgba|| fail "ES vertex-pulling render"
./render_run gl xmulti   out/port_gl_exp  data_render img/gl_xmulti.rgba   || fail "desktop expanded render"
./render_run es xloop    out/port_es      data_render img/es_xloop.rgba    || fail "ES expanded render (loop)"
./render_run es xhdr     out/port_es      data_render img/es_xhdr.rgba     2>&1 | sed 's/^/    /' ; [ "${PIPESTATUS[0]}" = "0" ] || fail "header drawer (loop)"
./render_run es xhdrext  out/port_es      data_render img/es_xhdrext.rgba  2>&1 | sed 's/^/    /' ; [ "${PIPESTATUS[0]}" = "0" ] || fail "header drawer (EXT)"
python3 - << 'PY' || FAILS=$((FAILS+1))
import numpy as np, sys
ref = np.fromfile('img/ref.rgba', dtype=np.uint8)
bg = np.array([26, 51, 77, 255], dtype=np.uint8)
cover = int((np.abs(ref.reshape(-1, 4).astype(int) - bg.astype(int)).sum(axis=1) > 6).sum())
print(f"  reference render: {cover} of {ref.size // 4} pixels touched by sprites ({100 * cover / (ref.size // 4):.1f}%)")
ok = True
for n, what in [('gl_multi', 'ported desktop, vertex pulling'), ('es_pull_loop', 'GLES, vertex pulling'), ('gl_xmulti', 'desktop, expanded vertices'),
                ('es_xloop', 'GLES, expanded vertices (loop of glDrawArraysIndirect)'), ('es_xhdr', 'GLES, expanded + IndirectDrawer (loop)'), ('es_xhdrext', 'GLES, expanded + IndirectDrawer (EXT multi-draw)')]:
    same = np.array_equal(ref, np.fromfile(f'img/{n}.rgba', dtype=np.uint8)); ok &= same
    print(f"  [{'PASS' if same else 'FAIL'}] {what:<58} identical to the original desktop render")
sys.exit(0 if ok else 1)
PY

echo; echo "== 5. GLES 3.1 requires a VAO for indirect draws (negative test)"
sed 's|g.GenVertexArrays(1, &vao); g.BindVertexArray(vao);|if (!getenv("NOVAO")) { g.GenVertexArrays(1, \&vao); g.BindVertexArray(vao); }|' "$HERE/render_run.c" > render_novao.c
gcc -O1 -I"$HERE" -c render_novao.c -o render_novao.o 2>/dev/null && g++ render_novao.o bismuth_glue.o -o render_novao -ldl
if NOVAO=1 ./render_novao es xloop out/port_es data_render img/novao.rgba 2>/dev/null; then fail "drawing without a VAO unexpectedly worked"; else pass "drawing without a VAO fails with GL_INVALID_OPERATION, as the spec says"; fi

echo; echo "== 6. C++ header tests (BismuthGLES.hpp)"
if ./test_header port_res out/port_es out/port_gl out/port_gl_exp; then pass "header tests"; else fail "header tests"; fi

echo; echo "== 7. tools/rename_optiun.py on the author's real mod.json / about.md"
cp "$HERE/fixtures/mod.json" mod.json; cp "$HERE/fixtures/about.md" about.md
python3 "$KIT/tools/rename_optiun.py" mod.json --developer Tester --about about.md | sed 's/^/    /'
python3 "$KIT/tools/rename_optiun.py" mod.json --developer Tester --about about.md >/dev/null    # second run: must change nothing more
python3 - << 'PY' || FAILS=$((FAILS+1))
import json, sys
orig = json.loads(open('../fixtures/mod.json', encoding='utf-8').read()); new = json.loads(open('mod.json', encoding='utf-8').read())
about = open('about.md', encoding='utf-8').read()
checks = {
  'id is tester.optiun': new['id'] == 'tester.optiun', 'name is optiun': new['name'] == 'optiun',
  'developers keep the upstream credit': new['developers'] == ['Tester', 'IliasHDZ'] and 'developer' not in new,
  'gd.android added, gd.win kept': new['gd'] == {'win': '2.2091', 'android': '2.2091'},
  'settings, resources, dependencies untouched': all(new[k] == orig[k] for k in ('settings', 'resources', 'dependencies', 'geode', 'version', 'links')),
  'credit note appended exactly once': about.count('personal Android build') == 1 and about.startswith(open('../fixtures/about.md', encoding='utf-8').read().rstrip()[:40]),
}
ok = True
for k, v in checks.items(): print(f"  [{'PASS' if v else 'FAIL'}] {k}"); ok &= v
sys.exit(0 if ok else 1)
PY

echo; echo "== 8. the C++ side of shared.h still compiles, and OutVertex has the layout the vertex attributes expect"
mkdir -p inc_orig inc_port; cp "$HERE/original_shaders/"* inc_orig/; cp "$HERE/original_shaders/"* inc_port/; cp "$KIT/resources/iliashdz.bismuth/"* inc_port/
# GCC-only complaint about a flexible array member in an otherwise empty struct (clang, the mod's compiler, accepts the original); same fix on both
sed -i 's/u_culledTriIndicies\[\]/u_culledTriIndicies[1]/' inc_orig/shared.h inc_port/shared.h
if g++ -std=c++20 -fsyntax-only -fpermissive -w -I"$HERE/stubs" -Iinc_orig "$HERE/cpp_side.cpp" 2>/dev/null; then pass "original shared.h parses as C++ (stub common.hpp)"; else fail "original shared.h does not parse with the stubs"; fi
if g++ -std=c++20 -fsyntax-only -fpermissive -w -DCHECK_OUTVERTEX -I"$HERE/stubs" -Iinc_port "$HERE/cpp_side.cpp"; then pass "ported shared.h parses as C++; sizeof(OutVertex)==32, offsets 0/8/16, sizeof(DrawCommand)==16"; else fail "ported shared.h breaks the C++ side"; fi

echo; if [ $FAILS -eq 0 ]; then echo "ALL VALIDATIONS PASSED"; else echo "$FAILS VALIDATION(S) FAILED"; fi
exit $FAILS
