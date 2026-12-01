#!/usr/bin/env python3
"""Reference include-flattener + prelude builder (the C++ port mirrors this logic)."""
import re, sys, os

INC = re.compile(r'^\s*#\s*include\s+"([^"]+)"')
EXT = re.compile(r'^\s*#\s*extension\s+GL_ARB_shading_language_include\b')

def flatten(path, root, seen=None):
    seen = set() if seen is None else seen
    out = []
    with open(path, encoding='utf-8') as f:
        text = f.read().replace('\r\n', '\n').replace('\r', '\n')
    for line in text.split('\n'):
        if EXT.match(line):
            continue
        m = INC.match(line)
        if m:
            name = m.group(1)
            if name in seen:
                continue
            seen.add(name)
            out.append(flatten(os.path.join(root, name), root, seen))
        else:
            out.append(line)
    return '\n'.join(out)

PRELUDE = {
    'gl': "#version 430 core\n#define GLSL\n",
    'gl_exp': "#version 430 core\n#define GLSL\n#define BISMUTH_EXPANDED_VERTICES\n",
    'es_pull': "#version 310 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\n#define GLSL\n",
    'es': "#version 310 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\n#define GLSL\n#define BISMUTH_EXPANDED_VERTICES\n",
}

def build(path, root, mode):
    return PRELUDE[mode] + flatten(path, root, set())

if __name__ == '__main__':
    mode, root, outdir = sys.argv[1], sys.argv[2], sys.argv[3]
    os.makedirs(outdir, exist_ok=True)
    for fn in sorted(os.listdir(root)):
        if fn.endswith(('.vert', '.frag', '.comp')):
            with open(os.path.join(outdir, fn), 'w') as f:
                f.write(build(os.path.join(root, fn), root, mode))
            print('wrote', os.path.join(outdir, fn))
