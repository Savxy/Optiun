#!/usr/bin/env python3
"""Synthetic scene generator for objectCulling.comp (exact std430/std140 layouts)."""
import numpy as np, sys, os, struct

def half_bits(x): return np.asarray(x, dtype=np.float16).view(np.uint16).astype(np.uint32)

def make_scene(outdir, seed, flip, dead, invisible, N=20000, M=500, G=64, W=64, P_SEQ=40):
    rng = np.random.default_rng(seed)
    os.makedirs(outdir, exist_ok=True)
    def save(binding, arr): np.ascontiguousarray(arr).tofile(os.path.join(outdir, f'b{binding}.bin'))

    # 0: color channels (RGBA8 packed in uint), 1101 entries
    save(0, rng.integers(0, 2**32, 1101, dtype=np.uint32))

    # 15: pulse entries (0 = reserved terminator so pulseIndex 0 means "none")
    pulses = [(0, 0, 0)]; seq_starts = []
    for _ in range(P_SEQ):
        seq_starts.append(len(pulses))
        for _ in range(int(rng.integers(1, 5))):
            value = int(rng.integers(0, 65536)) if rng.random() > 0.15 else int(rng.choice([0, 65535]))
            chan = int(rng.integers(0, 1101)) if rng.random() < 0.4 else 0
            flags = value | (chan << 16) | (1 << 30)
            for bit in (26, 27, 28, 29):
                if rng.random() < 0.3: flags |= (1 << bit)
            if flags & (1 << 28):   # HSV: colorOrHSV = hueAndFlags, hsvSatAndVal = halves
                hue = half_bits(rng.uniform(-180, 180)); f = 0
                if rng.random() < 0.5: f |= 0x20000000
                if rng.random() < 0.5: f |= 0x10000000
                c = int(hue) | f
                sv = int(half_bits(rng.uniform(0, 2))) | (int(half_bits(rng.uniform(0, 2))) << 16)
            else:
                c = int(rng.integers(0, 2**32)); sv = 0
            pulses.append((flags, c, sv))
        pulses.append((0, 0, 0))
    save(15, np.array(pulses, dtype=np.uint32))

    # 1: group combination states, stride 48
    gdt = np.dtype({'names': ['pos', 'loc', 'off', 'opacity', 'pulse'],
                    'formats': [('<f4', 4), ('<f4', 4), ('<f4', 2), '<f4', '<u4'],
                    'offsets': [0, 16, 32, 40, 44], 'itemsize': 48})
    gs = np.zeros(G, dtype=gdt)
    def rot_scale(n):
        a = rng.uniform(-0.3, 0.3, n); s = rng.uniform(0.8, 1.2, (n, 2))
        c, si = np.cos(a), np.sin(a)
        m = np.stack([c * s[:, 0], si * s[:, 0], -si * s[:, 1], c * s[:, 1]], axis=1)  # column-major mat2
        return m.astype(np.float32)
    gs['pos'] = rot_scale(G); gs['loc'] = rot_scale(G)
    gs['off'] = rng.uniform(-150, 150, (G, 2)).astype(np.float32)
    gs['opacity'] = rng.uniform(0.2, 1.0, G).astype(np.float32)
    gs['pulse'] = np.where(rng.random(G) < 0.5, 0, rng.choice(seq_starts, G)).astype(np.uint32)
    save(1, gs)

    # 2: object infos, stride 52
    odt = np.dtype({'names': ['rot', 'flags', 'aMin', 'aMax', 'fade', 'opac', 'baseCh', 'bH', 'bSV', 'detCh', 'dH', 'dSV', 'glow'],
                    'formats': ['<f4', '<i4', '<f4', '<f4', '<f4', '<u4', '<u4', '<u4', '<u4', '<u4', '<u4', '<u4', '<u4'],
                    'offsets': [0, 4, 8, 12, 16, 20, 24, 28, 32, 36, 40, 44, 48], 'itemsize': 52})
    ob = np.zeros(M, dtype=odt)
    ob['rot'] = np.where(rng.random(M) < 0.3, rng.uniform(-90, 90, M), 0).astype(np.float32)
    allowed = [0, 1, 2, 4, 5, 6, 7, 8, 9] + ([3] if invisible else [])   # bit 3 = invisible block
    fl = np.zeros(M, dtype=np.int32)
    for b in allowed:
        fl |= ((rng.random(M) < 0.25).astype(np.int32) << b)
    if invisible: fl[: M // 5] |= (1 << 3)
    ob['flags'] = fl
    ob['aMin'] = rng.uniform(0.3, 0.9, M).astype(np.float32); ob['aMax'] = rng.uniform(1.0, 1.5, M).astype(np.float32)
    ob['fade'] = rng.uniform(0, 120, M).astype(np.float32)
    ob['opac'] = rng.integers(0, 2**32, M, dtype=np.uint32)
    special = np.array([1000, 1001, 1004, 1005, 1006, 1007, 1009, 1012, 1013, 1014, 1010, 1011])  # incl. LIGHTER=1012
    ob['baseCh'] = np.where(rng.random(M) < 0.5, rng.choice(special, M), rng.integers(1, 1000, M)).astype(np.uint32)
    ob['detCh'] = np.where(rng.random(M) < 0.5, rng.choice(special, M), rng.integers(1, 1000, M)).astype(np.uint32)
    for hk, sk in (('bH', 'bSV'), ('dH', 'dSV')):
        h = half_bits(rng.uniform(-180, 180, M))
        f = np.where(rng.random(M) < 0.5, 0x20000000, 0).astype(np.uint32) | np.where(rng.random(M) < 0.5, 0x10000000, 0).astype(np.uint32)
        ob[hk] = h | f
        ob[sk] = half_bits(rng.uniform(0, 2, M)) | (half_bits(rng.uniform(0, 2, M)) << 16)
    ob['glow'] = rng.integers(0, 2**32, M, dtype=np.uint32)
    save(2, ob)

    # 3: game state UBO (std140), 160 bytes
    ubo = np.zeros(40, dtype=np.float32)
    ubo[0:16] = np.eye(4, dtype=np.float32).reshape(-1)             # u_mvp
    ubo[16] = 12.5; ubo[17] = 0.7                                   # u_timer, u_audioScale
    ubo[18:20] = (570, 320)                                         # u_cameraViewSize
    ubo[20:22] = (500, 200)                                         # u_cameraPosition
    ubo[22:24] = (1, 0); ubo[24:26] = (0, 1)                        # u_cameraRight, u_cameraUp
    ubo[26:28] = (570, 320)                                         # u_cameraSize
    ubo[28] = 500; ubo[29] = 1.0; ubo[30] = 570; ubo[31] = flip     # camX, zoom, winSizeWidth, levelFlipProgress
    ubo[32:34] = (570, 320); ubo[34] = 570; ubo[35] = 785           # u_winSize, u_screenRight, u_cameraUnzoomedX
    ubo[36:39] = rng.uniform(0, 1, 3)                               # u_specialLightBGColor (vec3 @144)
    ubo.view(np.uint32)[39] = 1 if dead else 0                      # u_gameStateFlags @156
    save(3, ubo)

    # input sprites (4), remap (7), pre-culled (10, 11), work groups (5), draw cmds (6), culled idx (9), raw sprites (12-14)
    isdt = np.dtype([('obj', '<u4'), ('type', '<u4'), ('start', '<u4'), ('count', '<u4')])
    isp = np.zeros(N, dtype=isdt)
    isp['obj'] = rng.integers(0, M, N); isp['type'] = rng.integers(0, 5, N)
    isp['count'] = rng.choice([1, 2, 4], N)
    isp['start'] = np.cumsum(isp['count']) - isp['count']          # disjoint triangle ranges, like the real renderer
    save(4, isp)
    # static mesh vertices (binding 8): 3 per triangle. ObjectVertex = {vec2 positionOffset, vec2 texCoord, int spriteIndex}, std430 stride 24
    T = int(isp['count'].sum())
    vdt = np.dtype({'names': ['pos', 'uv', 'spr'], 'formats': [('<f4', 2), ('<f4', 2), '<i4'], 'offsets': [0, 8, 16], 'itemsize': 24})
    vb = np.zeros(T * 3, dtype=vdt)
    vb['pos'] = rng.uniform(-14, 14, (T * 3, 2)); vb['uv'] = rng.uniform(0, 1, (T * 3, 2))
    vb['spr'] = np.repeat(np.repeat(np.arange(N, dtype=np.int32), isp['count']), 3)   # owner sprite of every vertex
    save(8, vb)
    save(7, rng.permutation(N).astype(np.uint32))
    start_pos = np.stack([rng.uniform(0, 3000, N), rng.uniform(0, 900, N)], axis=1).astype(np.float32)
    save(10, start_pos); save(11, rng.integers(0, G, N).astype(np.uint32))

    bounds = [i * N // W for i in range(W + 1)]
    cap = np.zeros(N + 1, dtype=np.uint64)  # per-input-index capacity prefix (tris)
    # capacity of a group = sum of indexCount of the sprites it may process (sprites reached via the remap)
    remap = np.fromfile(os.path.join(outdir, 'b7.bin'), dtype=np.uint32)
    tri_counts = isp['count'][remap]
    wg = np.zeros((W, 3), dtype=np.uint32); dc = np.zeros((W, 4), dtype=np.uint32); out_off = 0
    for w in range(W):
        s, e = bounds[w], bounds[w + 1]
        wg[w] = (s, e, out_off); dc[w] = (0, 1, out_off * 3, 0)
        out_off += int(tri_counts[s:e].sum())
    save(5, wg); save(6, dc)
    save(9, np.full(out_off, 0xFFFFFFFF, dtype=np.uint32))
    save('9x', np.full(out_off * 3 * 8, 0xCDCDCDCD, dtype=np.uint32))   # expanded path: 3 vertices x 8 floats per triangle
    save(12, np.full(N * 4, 0xCDCDCDCD, dtype=np.uint32))
    save(13, np.full(N * 2, 0xCDCDCDCD, dtype=np.uint32))
    save(14, np.full(N * 4, 0xCDCDCDCD, dtype=np.uint32))
    open(os.path.join(outdir, 'meta.txt'), 'w').write(f'{W}\n')

SCENARIOS = {
    's0_plain':        dict(seed=1, flip=0.0, dead=0, invisible=False),
    's1_flip_mid':     dict(seed=2, flip=0.3, dead=0, invisible=False),
    's2_flip_past':    dict(seed=3, flip=0.8, dead=0, invisible=False),
    's3_invisible':    dict(seed=4, flip=0.0, dead=0, invisible=True),
    's4_inv_dead':     dict(seed=5, flip=0.0, dead=1, invisible=True),
    's5_inv_flip':     dict(seed=6, flip=0.8, dead=0, invisible=True),
}
if __name__ == '__main__':
    base = sys.argv[1]
    for name, p in SCENARIOS.items():
        make_scene(os.path.join(base, name), **p); print('scene', name)
