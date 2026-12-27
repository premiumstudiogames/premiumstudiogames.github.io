# Builds data/countries.bin from world-atlas (Natural Earth 1:50m, TopoJSON) and world-countries (Arabic names):
# each country's Arabic name, its real area (km², on the sphere) and its rings in longitude / latitude.
# usage: python3 gen_countries.py <countries-50m.json> <world-countries countries.json> <out.bin>
import json, math, struct, sys
topo = json.load(open(sys.argv[1])); wc = json.load(open(sys.argv[2]))
ar = {}
for c in wc:
    n = c.get('ccn3'); t = c.get('translations', {}).get('ara', {}).get('common')
    if n and t: ar[int(n)] = t
sc, tr = topo['transform']['scale'], topo['transform']['translate']
arcs = []
for a in topo['arcs']:
    x = y = 0; pts = []
    for dx, dy in a: x += dx; y += dy; pts.append((x * sc[0] + tr[0], y * sc[1] + tr[1]))
    arcs.append(pts)
def arc(i): return arcs[i] if i >= 0 else arcs[~i][::-1]
def ring(r):
    out = []
    for i in r:
        p = arc(i); out.extend(p if not out else p[1:])
    return out
R = 6371.0088
def area(rg):   # spherical polygon area (km²)
    s = 0
    for i in range(len(rg) - 1):
        l1, p1 = map(math.radians, rg[i]); l2, p2 = map(math.radians, rg[i + 1])
        dl = l2 - l1
        if dl > math.pi: dl -= 2 * math.pi
        if dl < -math.pi: dl += 2 * math.pi
        s += dl * (2 + math.sin(p1) + math.sin(p2))
    return abs(s * R * R / 2)
out = []
for g in topo['objects']['countries']['geometries']:
    if 'arcs' not in g: continue
    polys = g['arcs'] if g['type'] == 'MultiPolygon' else [g['arcs']]
    rings = []; A = 0
    for poly in polys:
        for k, r in enumerate(poly):
            rg = ring(r); a = area(rg); A += a if k == 0 else -a; rings.append((k == 0, rg))
    cid = int(g['id']) if g.get('id', '').isdigit() else 0
    name = ar.get(cid) or g['properties'].get('name', '')
    out.append((name, A, rings))
b = bytearray(b'BCTY'); b += struct.pack('<I', len(out))
for name, A, rings in out:
    nb = name.encode('utf8'); b += struct.pack('<H', len(nb)) + nb + struct.pack('<fI', A, len(rings))
    for outer, rg in rings:
        b += struct.pack('<BI', 1 if outer else 0, len(rg))
        for lo, la in rg: b += struct.pack('<ff', lo, la)
open(sys.argv[3], 'wb').write(b)
print(len(out), 'countries,', len(b), 'bytes; e.g.', [(n, round(a)) for n, a, _ in out if n in ('السعودية', 'روسيا', 'غرينلاند')])
