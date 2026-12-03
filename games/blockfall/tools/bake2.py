# bake2.py in.ttf out.ttf: Arabic presentation forms for a font that shapes with GSUB (ccmp decomposes letters into a dotless
# body + dot marks, init/medi/fina change the body, GPOS puts the dots on): each form becomes a real glyph (a composite of the body and its dots)
import sys, unicodedata
from fontTools.ttLib import TTFont
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.ttLib.tables._g_l_y_f import Glyph, GlyphComponent
f = TTFont(sys.argv[1]); cmap = f.getBestCmap(); G = f['GSUB'].table; P = f['GPOS'].table; glyf = f['glyf']; hmtx = f['hmtx']
def subs(feat):
    out = []
    for fr in G.FeatureList.FeatureRecord:
        if fr.FeatureTag != feat: continue
        for li in fr.Feature.LookupListIndex:
            lk = G.LookupList.Lookup[li]
            for st in lk.SubTable:
                t = lk.LookupType
                if t == 7: t = st.ExtensionLookupType; st = st.ExtSubTable
                if t in (1, 2) and hasattr(st, 'mapping'): out.append((t, st.mapping))
    return out
FEAT = {k: subs(k) for k in ('ccmp', 'init', 'medi', 'fina', 'isol', 'rlig')}
def apply(seq, feat):
    for t, m in FEAT[feat]:
        r = []
        for g in seq:
            v = m.get(g)
            if v is None: r.append(g)
            elif isinstance(v, str): r.append(v)
            else: r.extend(v)
        seq = r
    return seq
# mark-to-base anchors (GPOS type 4): classes belong to their subtable
MB = []
for lk in P.LookupList.Lookup:
    for st in lk.SubTable:
        t = lk.LookupType
        if t == 9: t = st.ExtensionLookupType; st = st.ExtSubTable
        if t != 4: continue
        mk = {g: (st.MarkArray.MarkRecord[i].Class, st.MarkArray.MarkRecord[i].MarkAnchor) for i, g in enumerate(st.MarkCoverage.glyphs)}
        bs = {g: st.BaseArray.BaseRecord[i].BaseAnchor for i, g in enumerate(st.BaseCoverage.glyphs)}
        MB.append((mk, bs))
def attach(base, mark):
    for mk, bs in MB:
        if mark in mk and base in bs:
            c, ma = mk[mark]; ba = bs[base][c]
            if ba is not None: return ba.XCoordinate - ma.XCoordinate, ba.YCoordinate - ma.YCoordinate
    return None
marks = {m for mk, _ in MB for m in mk}
LIG = {}
for fr in G.FeatureList.FeatureRecord:
    if fr.FeatureTag not in ('rlig', 'liga', 'calt', 'dlig'): continue
    for li in fr.Feature.LookupListIndex:
        lk = G.LookupList.Lookup[li]
        for st in lk.SubTable:
            t = lk.LookupType
            if t == 7: t = st.ExtensionLookupType; st = st.ExtSubTable
            if t == 4:
                for first, L in st.ligatures.items():
                    for l in L: LIG[(first,) + tuple(l.Component)] = l.LigGlyph
def lig(seq):
    r = LIG.get(tuple(seq)); return [r] if r else seq
order = f.getGlyphOrder(); new = {}; made = 0
def glyph_for(seq, name):
    global made
    if len(seq) == 1: return seq[0]
    base = seq[0]; comps = [GlyphComponent()]; comps[0].glyphName = base; comps[0].x = comps[0].y = 0; comps[0].flags = 0
    for mk in seq[1:]:
        o = attach(base, mk)
        if o is None: return None
        gc = GlyphComponent(); gc.glyphName = mk; gc.x, gc.y = o; gc.flags = 0; comps.append(gc)
    g = Glyph(); g.numberOfContours = -1; g.components = comps; glyf[name] = g; hmtx[name] = hmtx[base]; made += 1
    return name
for cp in list(range(0xFB50, 0xFE00)) + list(range(0xFE70, 0xFF00)):
    if cp in cmap: continue
    d = unicodedata.decomposition(chr(cp))
    if not d.startswith('<'): continue
    tag, *codes = d.split(); codes = [int(c, 16) for c in codes]; form = {'<initial>': 'init', '<medial>': 'medi', '<final>': 'fina', '<isolated>': 'isol'}.get(tag)
    if not form or any(c not in cmap for c in codes): continue
    if len(codes) == 1:
        seq = apply(apply([cmap[codes[0]]], 'ccmp'), form)
        g = glyph_for(seq, 'pf%04X' % cp)
        if g: new[cp] = g
    elif len(codes) == 2 and codes[0] == 0x0644:
        lam = apply(apply([cmap[0x0644]], 'ccmp'), 'init' if form == 'isol' else 'medi'); alef = apply(apply([cmap[codes[1]]], 'ccmp'), 'fina')
        L = 'lam-ar.init.Alef' if form == 'isol' else 'lam-ar.medi.Alef'; A = 'alef-ar.fina.Lam'
        if L in glyf.glyphs and A in glyf.glyphs:
            name = 'pf%04X' % cp; comps = []
            a = GlyphComponent(); a.glyphName = A; a.x = 0; a.y = 0; a.flags = 0; comps.append(a)
            for mk in alef[1:]:   # hamza / madda on the alef
                o = attach(A, mk) or attach(alef[0], mk)
                if o: gc = GlyphComponent(); gc.glyphName = mk; gc.x, gc.y = o; gc.flags = 0; comps.append(gc)
            l = GlyphComponent(); l.glyphName = L; l.x = hmtx[A][0]; l.y = 0; l.flags = 0; comps.append(l)
            g = Glyph(); g.numberOfContours = -1; g.components = comps; glyf[name] = g; hmtx[name] = (hmtx[A][0] + hmtx[L][0], 0); new[cp] = name
f.setGlyphOrder(glyf.glyphOrder)
for t in f['cmap'].tables:
    if t.isUnicode(): t.cmap.update(new)
f.save(sys.argv[2]); print(sys.argv[2], 'forms', len(new), 'composites', made)
