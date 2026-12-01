"""Expanded-vertices design (GLES): the vertex stream the compute shader writes must equal an independent numpy
reconstruction made from the ORIGINAL pipeline's outputs (triangle indices + RawSprite_* + mesh vertices)."""
import numpy as np, os, sys
vdt = np.dtype({'names': ['pos', 'uv', 'spr'], 'formats': [('<f4', 2), ('<f4', 2), '<i4'], 'offsets': [0, 8, 16], 'itemsize': 24})
INVIS = ('s3_invisible', 's4_inv_dead', 's5_inv_flip'); SENT = 0xCDCDCDCD
def load(v, s, b, dt=np.uint32): return np.fromfile(f'runs/{v}/{s}/o{b}.bin', dtype=dt)
def ulps(a, b):  # distance in representable float32 values
    ia, ib = a.view(np.int32).astype(np.int64), b.view(np.int32).astype(np.int64)
    ia = np.where(ia < 0, -(2**31) - ia, ia); ib = np.where(ib < 0, -(2**31) - ib, ib)
    return np.abs(ia - ib)
# numpy has no fused multiply-add while GPU compilers contract a*b+c into one rounding step, so a few ulp of difference
# in the positions is expected (uv and color are plain copies and must be bit-exact). The pixel-for-pixel render test
# against the original pipeline is the real equivalence check; this one only catches gross errors.
TOL_ULPS = 4
allok = True
for s in sorted(os.listdir('data')):
    ref = 'origfix_gl' if s in INVIS else 'orig_gl'
    dc = load(ref, s, 6).reshape(-1, 4); idx = load(ref, s, 9)
    col = load(ref, s, 12, np.float32).reshape(-1, 4); pos = load(ref, s, 13, np.float32).reshape(-1, 2); lt = load(ref, s, 14, np.float32).reshape(-1, 4)
    wg = np.fromfile(f'data/{s}/b5.bin', dtype=np.uint32).reshape(-1, 3); vb = np.fromfile(f'data/{s}/b8.bin', dtype=vdt)
    slots = np.concatenate([np.arange(wg[g, 2], wg[g, 2] + dc[g, 0] // 3) for g in range(len(wg))]).astype(np.int64)
    tris = idx[slots].astype(np.int64); spr = vb['spr'][tris * 3].astype(np.int64); m = lt[spr]
    exp = np.zeros((len(slots), 3, 8), dtype=np.float32)
    for k in range(3):
        v = vb[tris * 3 + k]; vx, vy = v['pos'][:, 0], v['pos'][:, 1]
        exp[:, k, 0] = pos[spr, 0] + (m[:, 0] * vx + m[:, 2] * vy)      # GLSL: mat2 * vec2 = col0 * v.x + col1 * v.y
        exp[:, k, 1] = pos[spr, 1] + (m[:, 1] * vx + m[:, 3] * vy)
        exp[:, k, 2:4] = v['uv']; exp[:, k, 4:8] = col[spr]
    print(f'{s}: {len(slots)} triangles ({len(slots) * 3} vertices) emitted by the original pipeline')
    rows = {}
    for variant in ('port_gl_exp', 'port_es'):
        ob = load(variant, s, 9, np.float32).reshape(-1, 8)
        act = np.stack([ob[slots * 3 + k] for k in range(3)], axis=1)
        written = int(np.count_nonzero(~np.all(ob.view(np.uint32) == SENT, axis=1)))
        pos_ulps = int(ulps(act[:, :, 0:2], exp[:, :, 0:2]).max()) if len(slots) else 0
        copies_ok = np.array_equal(act[:, :, 2:8].view(np.uint32), exp[:, :, 2:8].view(np.uint32))
        dc_ok = np.array_equal(load(variant, s, 6), load(ref, s, 6))
        ok = copies_ok and pos_ulps <= TOL_ULPS and written == len(slots) * 3 and dc_ok
        allok &= ok; rows[variant] = ob
        print(f'  {variant:<12} {"OK " if ok else "BAD"} uv+color bit-exact: {copies_ok} | position max error: {pos_ulps} ulp | vertices written: {written} (expected {len(slots) * 3}) | draw commands == original: {dc_ok}')
    same = np.array_equal(rows['port_gl_exp'].view(np.uint32), rows['port_es'].view(np.uint32)); allok &= same
    print(f'  port_gl_exp vs port_es   {"IDENTICAL (bit-exact)" if same else "DIFFERENT"}')
print('\nALL EXPANDED-PATH CHECKS PASSED' if allok else '\nEXPANDED-PATH MISMATCHES FOUND')
sys.exit(0 if allok else 1)
