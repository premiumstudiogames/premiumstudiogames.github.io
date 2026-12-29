#!/usr/bin/env python3
# The original's translations (game.js: I18ROWS + I18ROWS_X) -> data/i18.tsv: Arabic as written, English, Fusha, Saudi; one row a line
# ("{}" marks a part that changes, e.g. a number). Run from the repo root.
import sys, re
src = open('games/blockfall/web/play/game/game.js', encoding='utf8').read()
def arr(name):
    i = src.index('const ' + name + '=['); j = i + len('const ' + name + '='); depth = 0; k = j
    while True:
        c = src[k]
        if c in '"\'':
            q = c; k += 1
            while src[k] != q: k += 2 if src[k] == '\\' else 1
        elif c == '[': depth += 1
        elif c == ']':
            depth -= 1
            if depth == 0: return src[j:k + 1]
        k += 1
def strings(row):
    out = []; k = 0
    while k < len(row):
        c = row[k]
        if c in '"\'':
            q = c; k += 1; s = ''
            while row[k] != q:
                if row[k] == '\\': s += {'n': '\n', 't': '\t'}.get(row[k + 1], row[k + 1]); k += 2
                else: s += row[k]; k += 1
            out.append(s)
        k += 1
    return out
rows = []
for name in ('I18ROWS', 'I18ROWS_X'):
    a = arr(name)[1:-1]; depth = 0; cur = ''; k = 0
    while k < len(a):
        c = a[k]
        if c in '"\'':
            q = c; e = k + 1
            while a[e] != q: e += 2 if a[e] == '\\' else 1
            if depth: cur += a[k:e + 1]
            k = e + 1; continue
        if c == '[': depth += 1; cur = '' if depth == 1 else cur + c
        elif c == ']':
            depth -= 1
            if depth == 0: rows.append(strings(cur)); cur = ''; k += 1; continue
            cur += c
        elif depth: cur += c
        k += 1
with open('games/blocki-cpp/data/i18.tsv', 'w', encoding='utf8') as f:
    n = 0
    for r in rows:
        r = (r + ['', '', '', ''])[:4]
        if not r[0] or not r[1]: continue
        f.write('\t'.join(x.replace('\t', ' ').replace('\n', '\\n') for x in r) + '\n'); n += 1
print('rows', n)
