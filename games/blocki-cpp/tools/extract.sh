#!/usr/bin/env bash
# Pulls the data the C++ BLOCK I needs straight out of the original game (so it matches it exactly):
# the block picture sheet (atlas.png), the block / item table (mats.json), the tiles' average colours (tavg.json),
# the constants (const.json) and the world rules the original runs (reference/world-worker.js: generation + meshing).
# Run from the repo root; needs the web runtime's premium_web.node and xvfb.
set -e
D=$(mktemp -d)
xvfb-run -a -s "-screen 0 1600x900x24" node native/web/runtime/boot.js games/blockfall/web --size 1280x720 --data "$D/data" --drive games/blocki-cpp/tools/extract-drive.txt --log "$D/log.txt" >/dev/null 2>&1 || true
python3 - "$D" <<'PY'
import json, base64, sys
d = json.load(open(sys.argv[1] + '/data/localStorage.json', encoding='utf8')); o = 'games/blocki-cpp/'
open(o + 'reference/world-worker.js', 'w', encoding='utf8').write(d['bfx_wk'])
open(o + 'data/mats.json', 'w', encoding='utf8').write(d['bfx_mats']); open(o + 'data/tavg.json', 'w').write(d['bfx_tavg']); open(o + 'data/const.json', 'w').write(d['bfx_const'])
open(o + 'data/cm.png', 'wb').write(base64.b64decode(d['bfx_cm'].split(',', 1)[1])); open(o + 'data/ores.json', 'w').write(d['bfx_ores'])
open(o + 'data/atlas.png', 'wb').write(base64.b64decode(d['bfx_atlas'].split(',', 1)[1]))
PY
echo done
