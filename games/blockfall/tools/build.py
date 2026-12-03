#!/usr/bin/env python3
# Puts the game's code (src/*.js, in name order, as one script) into BLOCKFALL.pge.json as SC_BlockWorld.
# Edit the files in src/, then run: python3 tools/build.py
import json, os, glob, sys
here = os.path.dirname(os.path.abspath(__file__)); root = os.path.dirname(here)
files = sorted(glob.glob(os.path.join(root, 'src', '*.js')))
code = ''.join(open(f, encoding='utf-8').read().rstrip('\n') + '\n' for f in files)
p = os.path.join(root, 'BLOCKFALL.pge.json'); d = json.load(open(p, encoding='utf-8'))
d['assets']['scripts']['SC_BlockWorld']['code'] = code
json.dump(d, open(p, 'w', encoding='utf-8'), ensure_ascii=False, indent=1)
print('SC_BlockWorld:', len(files), 'files,', code.count('\n'), 'lines,', len(code), 'bytes')
