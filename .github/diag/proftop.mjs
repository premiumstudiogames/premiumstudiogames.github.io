// prints where a CPU profile spent its time: self time per function, and total time per function (top N)
import fs from 'node:fs';
const p = JSON.parse(fs.readFileSync(process.argv[2], 'utf8')), N = +(process.argv[3] || 45);
const byId = new Map(p.nodes.map(n => [n.id, n])); const self = new Map();
const dts = p.timeDeltas; let total = 0; for (let i = 0; i < p.samples.length; i++) { const d = dts[i] || 0; total += d; self.set(p.samples[i], (self.get(p.samples[i]) || 0) + d); }
const key = n => `${n.callFrame.functionName || '(anon)'} ${(n.callFrame.url || '').split('/').pop()}:${n.callFrame.lineNumber + 1}`;
const parent = new Map(); for (const n of p.nodes) for (const c of n.children || []) parent.set(c, n.id);
const S = new Map(), T = new Map();
for (const [id, t] of self) { const n = byId.get(id); S.set(key(n), (S.get(key(n)) || 0) + t); const seen = new Set(); let x = id; while (x != null) { const k = key(byId.get(x)); if (!seen.has(k)) { seen.add(k); T.set(k, (T.get(k) || 0) + t); } x = parent.get(x); } }
const show = (m, t) => { console.log('== ' + t + ' (total ' + (total / 1e6).toFixed(1) + ' s)'); [...m].sort((a, b) => b[1] - a[1]).slice(0, N).forEach(([k, v]) => console.log((v / 1e6).toFixed(2).padStart(8) + ' s  ' + (100 * v / total).toFixed(1).padStart(5) + '%  ' + k)); };
show(S, 'self'); show(T, 'total');
