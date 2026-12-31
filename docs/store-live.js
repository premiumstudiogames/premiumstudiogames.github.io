/* Premium Games · the store's live catalogue (PORTAL.md).
   Every game has one page in the database: pc_games/<id>. The studio's own games (games-data.js) carry official: true and
   are edited in the partner portal (partner/); what is saved there shows in the store, the app and the phone at once.
   games-data.js stays the built-in copy: it shows until the database answers (or when it can't), and an official game
   that was never moved into the database keeps it. Engine games still come from catalog.json (Premium Cloud). */
import { collection, query, where, onSnapshot } from "https://www.gstatic.com/firebasejs/10.12.2/firebase-firestore.js";

const lines = t => Array.isArray(t) ? t.map(s => String(s).trim()).filter(Boolean) : String(t || "").split(/\n+/).map(s => s.trim()).filter(Boolean);
const list = t => Array.isArray(t) ? t.map(s => String(s).trim()).filter(Boolean) : String(t || "").split(/[,،]/).map(s => s.trim()).filter(Boolean);
const REQ_ROWS = [["os", "النظام"], ["cpu", "المعالج"], ["ram", "الذاكرة"], ["gpu", "كرت الشاشة"], ["disk", "المساحة"]];

/* a database page → the store's game fields (only the ones the page has; the rest stay as games-data.js has them) */
export function pageToGame(x) {
  const g = {};
  if (x.title) g.title = String(x.title);
  if (x.titleEn) g.en = String(x.titleEn).toUpperCase();
  if (x.sub != null) g.sub = String(x.sub);
  if (x.tagline != null || x.sub != null) g.tagline = String(x.tagline != null ? x.tagline : x.sub);
  if (x.about != null) g.about = lines(x.about);
  if (x.features != null) g.feat = lines(x.features);
  if (x.tags != null) g.tags = list(x.tags);
  if (x.lang) g.ar = x.lang !== "en";
  if (Array.isArray(x.editions) && x.editions.length) g.editions = x.editions.filter(e => e && e.id && !e.off).map(e => {
    const p = x.prices && e.id in x.prices ? x.prices[e.id] : e.price;
    const o = { id: String(e.id), name: String(e.name || e.id), price: p == null || p === "" ? null : Math.max(0, +p || 0), d: String(e.d || "") };
    if (e.gold) o.gold = true; if (e.studio) o.studio = true; return o; });
  g.hidden = x.status === "hidden" || x.status === "draft";
  return g;
}
export function pageToReq(x) {
  const R = x.req || {}, row = o => REQ_ROWS.map(([k, n]) => [n, o && o[k]]).filter(r => r[1]);
  return R.min || R.rec ? { min: row(R.min), rec: row(R.rec) } : null;
}
export function pageToPics(x) { return x.cover || (x.shots && x.shots.length) ? { cover: x.cover || "", shots: (x.shots || []).filter(Boolean) } : null; }

/* the store's built-in games → a database page (what the portal writes the first time it saves one) */
export function gameToPage(g, req, pics) {
  const row = r => Object.fromEntries(REQ_ROWS.map(([k, n]) => [k, ((r || []).find(x => x[0] === n) || [])[1] || ""]));
  return { title: g.title || "", titleEn: g.en || g.title || "", sub: g.sub || "", tagline: g.tagline || "", about: (g.about || []).join("\n"), features: (g.feat || []).join("\n"),
    tags: (g.tags || []).join("، "), lang: g.ar === false ? "en" : "ar",
    editions: (g.editions || []).map(e => ({ id: e.id, name: e.name, price: e.price == null ? null : e.price, d: e.d || "", ...(e.gold ? { gold: true } : {}), ...(e.studio ? { studio: true } : {}) })),
    prices: Object.fromEntries((g.editions || []).filter(e => e.price != null).map(e => [e.id, e.price])),
    req: req ? { min: row(req.min), rec: row(req.rec) } : { min: {}, rec: {} },
    cover: pics && pics[0] || "", shots: pics ? pics.slice(1) : [], status: g.hidden ? "hidden" : "published" };
}

/* watch the studio's games' pages; cb gets [{id, ...page}] each time one changes */
export function watchOfficial(fs, cb) {
  try { return onSnapshot(query(collection(fs, "pc_games"), where("official", "==", true)), s => cb(s.docs.map(d => ({ id: d.id, ...d.data() }))), () => {}); }
  catch (e) { return () => {}; }
}
/* put the pages over a list of games (the same objects, so every part of the page that holds them sees it) */
export function applyOfficial(games, pages, opt = {}) {
  const base = applyOfficial.base || (applyOfficial.base = new Map()), seen = new Set();
  for (const x of pages) {
    let g = games.find(v => v.id === x.id);
    if (!g) { if (!/^[a-z0-9][a-z0-9-]{1,39}$/.test(x.id)) continue; g = { id: x.id, title: x.id, en: x.id.toUpperCase(), ar: true, pcOnly: true, sub: "", tagline: "", about: [], feat: [], tags: [], editions: [], live: true }; games.push(g); }
    if (!base.has(g)) base.set(g, JSON.parse(JSON.stringify(g)));
    Object.assign(g, base.get(g), pageToGame(x)); seen.add(g);
    const r = pageToReq(x); if (r && opt.req) opt.req[x.id] = r;
    const p = pageToPics(x); window.PG_LIVE_PICS = window.PG_LIVE_PICS || {};
    if (p) { window.PG_LIVE_PICS[x.id] = p; if (opt.pics) opt.pics[x.id] = [p.cover, ...p.shots].filter(Boolean); } else delete window.PG_LIVE_PICS[x.id];
  }
  // a page taken out of the database: the game goes back to its built-in copy (or away, if it only lived in the database)
  for (const [g, b] of base) if (!seen.has(g) && games.includes(g)) { for (const k of Object.keys(g)) delete g[k]; Object.assign(g, b); if (b.live) g.hidden = true; if (window.PG_LIVE_PICS) delete window.PG_LIVE_PICS[g.id]; }
}
