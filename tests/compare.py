"""Vertex-pulling design: original desktop shaders vs ported desktop vs ported GLES, bit-exact on every output buffer."""
import numpy as np, os, sys
BUFS = {6: 'drawCommands', 9: 'culledTriIdx', 12: 'RawSprite.color', 13: 'RawSprite.position', 14: 'RawSprite.localTransform'}
INVIS = ('s3_invisible', 's4_inv_dead', 's5_inv_flip')
def load(v, s, b): return np.fromfile(f'runs/{v}/{s}/o{b}.bin', dtype=np.uint32)
def stats(v, s):
    dc = load(v, s, 6).reshape(-1, 4); col = load(v, s, 12).reshape(-1, 4)
    return int(np.count_nonzero(~np.all(col == 0xCDCDCDCD, axis=1))), int(dc[:, 0].sum() // 3)
def cmp(a, b, s, label):
    ok = True; msgs = []
    for k, name in BUFS.items():
        x, y = load(a, s, k), load(b, s, k)
        if x.shape != y.shape or not np.array_equal(x, y):
            ok = False; d = np.flatnonzero(x != y); fx, fy = x.view(np.float32), y.view(np.float32)
            with np.errstate(all='ignore'): rel = np.abs(fx[d] - fy[d]) / np.maximum(np.abs(fx[d]), 1e-30)
            msgs.append(f'{name}: {len(d)} words differ' + (f', max rel err {np.nanmax(rel):.3g}' if k not in (6, 9) else ''))
    print(f'  {label:<30} {"IDENTICAL (bit-exact)" if ok else "DIFFERENT -> " + "; ".join(msgs)}')
    return ok
allok = True
for s in sorted(os.listdir('data')):
    w, tris = stats('port_es_pull', s)
    print(f'{s}: {w} sprites written, {tris} triangles emitted')
    ref = 'origfix_gl' if s in INVIS else 'orig_gl'
    allok &= cmp(ref, 'port_gl', s, f'{ref} vs port_gl')
    allok &= cmp(ref, 'port_es_pull', s, f'{ref} vs port_es_pull')
    allok &= cmp('port_gl', 'port_es_pull', s, 'port_gl vs port_es_pull')
    if s in INVIS: cmp('orig_gl', 'origfix_gl', s, '(info) orig vs orig-fixed')
print('\nALL IDENTICAL' if allok else '\nMISMATCHES FOUND')
sys.exit(0 if allok else 1)
