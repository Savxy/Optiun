#!/usr/bin/env python3
"""Render scene: a regular scene plus an orthographic MVP for the camera and a sprite atlas texture."""
import numpy as np, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gen_data import make_scene
def make(outdir, seed=11):
    make_scene(outdir, seed=seed, flip=0.0, dead=0, invisible=False)
    rng = np.random.default_rng(seed + 100)
    ubo = np.fromfile(f'{outdir}/b3.bin', dtype=np.float32)
    ubo[0:16] = 0; ubo[0] = 2 / 570; ubo[5] = 2 / 320; ubo[10] = 1; ubo[15] = 1
    ubo[12] = -500 * 2 / 570 - 1; ubo[13] = -200 * 2 / 320 - 1               # column-major ortho for camera (500,200) 570x320
    ubo.tofile(f'{outdir}/b3.bin')
    rng.integers(100, 256, 64 * 64 * 4, dtype=np.uint8).tofile(f'{outdir}/atlas.bin')
if __name__ == '__main__':
    make(sys.argv[1]); print('render scene ready; triangles:', os.path.getsize(sys.argv[1] + '/b8.bin') // 24 // 3)
