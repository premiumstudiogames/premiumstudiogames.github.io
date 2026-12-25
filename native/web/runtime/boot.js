// Premium Web Runtime: starts a game written for a web browser. Node side: the page gets its own JavaScript world (a V8
// context of its own: fast globals, nothing of Node in it), the runtime files run in it, then the page (play/index.html):
// its styles, its scripts in order, then frames until the window closes.
//   node boot.js <game folder> [--size WxH] [--full] [--drive file] [--log file]
// The game folder: game.json ({ id, title, page: "play/index.html", fonts: [{family, weight, style, file}] }), play/, assets/.
'use strict';
const fs = require('fs'), path = require('path'), vm = require('vm'), os = require('os'), v8 = require('v8'), crypto = require('crypto');
const { Worker: ThreadWorker } = require('worker_threads');
// ---- the guardian (dual servers): a server copy runs under a small watcher with no window. If the server stops by itself
// (a crash, or no frame for 90 s), the watcher starts it again in 3 s with the same world (its save + journal); a stop
// that was asked for (exit code 0) ends both. More than 5 crashes in 10 minutes: it stays stopped and says why.
if (process.env.PW_GUARD === '1') {
  const D = process.env.PW_DATA || '.', RUNF = path.join(D, 'running.json'), STOPF = path.join(D, 'stop'), LOG = path.join(D, 'guardian.txt');
  const rd = () => { try { return JSON.parse(fs.readFileSync(RUNF, 'utf8')); } catch (e) { return {}; } };
  const wr = o => { try { fs.writeFileSync(RUNF, JSON.stringify(Object.assign(rd(), o, { gpid: process.pid }))); } catch (e) {} };
  const glog = t => { try { fs.appendFileSync(LOG, new Date().toISOString() + ' ' + t + '\n'); } catch (e) {} };
  let sea = false; try { sea = require('node:sea').isSea(); } catch (e) {}
  const cargs = sea ? process.argv.slice(2) : process.argv.slice(1); const env = Object.assign({}, process.env); delete env.PW_GUARD;
  let child = null, crashes = [], started = 0;
  const start = () => { started = Date.now(); child = require('child_process').spawn(process.execPath, cargs, { env, stdio: 'ignore', windowsHide: true }); wr({ pid: child.pid, beat: Date.now() }); glog('server started (pid ' + child.pid + ')');
    child.on('exit', (code, sig) => { child = null; glog('server exited code=' + code + ' signal=' + sig);
      if (fs.existsSync(STOPF) || code === 0 || code === 3) { try { fs.rmSync(STOPF, { force: true }); if (code !== 3 && !rd().err) fs.rmSync(RUNF, { force: true }); } catch (e) {} process.exit(0); }
      const now = Date.now(); crashes = crashes.filter(t => now - t < 600000); if (code !== 4) crashes.push(now);   // 4: restarting on purpose (took its world back)
      if (crashes.length > 5) { wr({ err: 'السيرفر طاح أكثر من 5 مرات في 10 دقايق، فوقّفناه. شوف السجل في مجلد السيرفر', pid: 0 }); glog('too many crashes, giving up'); process.exit(1); }
      wr({ restarting: now, restarts: (rd().restarts || 0) + 1 }); setTimeout(start, 3000); }); };
  // a server that hangs (no frame for 90 s) is stopped, so it starts again
  setInterval(() => { if (!child || Date.now() - started < 120000) return; const r = rd(); if (r.beat && Date.now() - r.beat > 90000) { glog('no heartbeat for ' + Math.round((Date.now() - r.beat) / 1000) + ' s, restarting'); try { child.kill(); } catch (e) {} } }, 10000);
  start(); return;
}
const HERE = __dirname;
const args = process.argv.slice(2);
const opt = k => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : null; };
const GAME = path.resolve(process.env.PW_GAME || args.find((a, i) => !a.startsWith('--') && (i === 0 || !args[i - 1].startsWith('--'))) || '.');
const meta = JSON.parse(fs.readFileSync(path.join(GAME, 'game.json'), 'utf8'));
// Like Steam: a game sold on Premium Games runs only through it. Started any other way (its own icon, its folder), it asks
// Premium Games to start it (Premium Games opens first if it's closed: it updates the game, knows it runs, then starts it)
// and stops here. Its own servers, self-tests (--drive) and the engine's editor are not players starting the game.
if (meta.store && process.env.PREMIUM_GAMES !== '1' && !process.env.PW_SERVER && !process.env.PW_NOSTORE && !args.includes('--drive') && process.platform === 'win32') {
  try { require('child_process').spawn('explorer.exe', ['premiumstudio://launch/' + meta.store], { detached: true, stdio: 'ignore', windowsHide: true }).unref(); } catch (e) {}
  process.exit(0); }
const DATA = process.env.PW_DATA || (args.includes('--data') ? path.resolve(args[args.indexOf('--data') + 1]) : null) || path.join(process.platform === 'win32' ? (process.env.APPDATA || os.homedir()) : path.join(os.homedir(), '.local', 'share'), 'PremiumGames', meta.id || 'game');
fs.mkdirSync(DATA, { recursive: true });
const modPath = [path.join(HERE, 'premium_web.node'), path.join(HERE, '..', 'premium_web.node'), process.env.PW_MODULE || ''].find(p => p && fs.existsSync(p));
// online play's WebRTC add-on first: its own C++ code must not bind to the copies inside premium_web.node (Linux)
try { require(path.join(HERE, 'node_modules', 'node-datachannel', 'build', 'Release', 'node_datachannel.node')); } catch (e) {}
const N = require(modPath);
const size = (opt('--size') || meta.size || '1280x720').split('x').map(Number);
const logFile = opt('--log') || path.join(DATA, 'log.txt');
if (!N.init(meta.title || 'Premium Engine', size[0], size[1], args.includes('--full') || process.env.PREMIUM_CONSOLE === '1', logFile, !opt('--size') && !!meta.maximized)) { console.error('no window (see ' + logFile + ')'); process.exit(1); }
const log = (...a) => { const s = a.map(x => typeof x === 'string' ? x : x && x.stack ? x.stack : (() => { try { return JSON.stringify(x); } catch (e) { return String(x); } })()).join(' '); N.log(s); if (process.env.PW_ECHO) process.stdout.write(s + '\n'); };
// ---- URLs of the game's files: the page lives at app://game/<page>
let PAGE_URL = 'https://game.premium/' + (meta.page || 'play/index.html');
function localPath(u) { let url; try { url = new URL(u, 'https://game.premium/' + (meta.page || 'play/index.html')); } catch (e) { return null; } if (url.host !== 'game.premium') return null; const p = path.join(GAME, decodeURIComponent(url.pathname)); if (!p.startsWith(GAME)) return null; return p; }
// Falcon: a sealed build keeps the game's page code in game/game.falcon (AES-256-GCM); it is opened here, in memory only
const FALCON = globalThis[Symbol.for('premium.falcon')] || null;
const VAULT = (() => { if (!FALCON) return null; const f = path.join(GAME, 'game.falcon'); if (!fs.existsSync(f)) return null;
  try { const b = fs.readFileSync(f); if (b.subarray(0, 5).toString() !== 'PWFV1') throw new Error('not a vault');
    const d = crypto.createDecipheriv('aes-256-gcm', FALCON.key, b.subarray(5, 17)); d.setAuthTag(b.subarray(17, 33));
    const j = JSON.parse(require('zlib').gunzipSync(Buffer.concat([d.update(b.subarray(33)), d.final()])).toString('utf8'));
    const m = new Map(); for (const k in j) m.set(k, Buffer.from(j[k], 'base64')); return m; }
  catch (e) { N.messageBox(0, 'Falcon', 'ملفات اللعبة تالفة. أعد تثبيتها من Premium Games.'); process.exit(3); } })();
// ---- PMS (PREMIUM Modular System): parts of the game installed apart (like Halo MCC / Call of Duty HQ). Premium Games puts
// each in game/PMS/<id>/ with the files at their own places; a file the game asks for that isn't in the game itself is looked
// for in the installed parts. pms.lock.json (inside the game, so Falcon signs it) holds every part's files and hashes: a part
// file that doesn't match is never used. PMS/catalog.json (from Premium Games) says which parts exist and which are in.
const PMS_DIR = path.join(GAME, 'PMS');
const PMS = (() => { const r = { catalog: [], installed: [], lock: null };
  try { r.lock = JSON.parse(Buffer.from(readBase(path.join(GAME, 'pms.lock.json')) || '').toString('utf8')); } catch (e) {}
  try { r.catalog = (JSON.parse(fs.readFileSync(path.join(PMS_DIR, 'catalog.json'), 'utf8')).modules || []).filter(m => m && /^[a-z0-9-]{1,32}$/.test(m.id)); } catch (e) {}
  r.installed = pmsScan();
  return r; })();
function pmsScan() { try { return fs.readdirSync(PMS_DIR, { withFileTypes: true }).filter(d => d.isDirectory() && /^[a-z0-9-]{1,32}$/.test(d.name) && fs.existsSync(path.join(PMS_DIR, d.name, 'pms.json'))).map(d => d.name).sort(); } catch (e) { return []; } }
function readBase(p) { if (VAULT) { const rel = path.relative(GAME, path.resolve(p)).split(path.sep).join('/'); const v = VAULT.get(rel); if (v) return new Uint8Array(v.buffer, v.byteOffset, v.length); }
  try { const b = fs.readFileSync(p); return new Uint8Array(b.buffer, b.byteOffset, b.length); } catch (e) { return null; } }
function readFile(p) { const b = readBase(p); if (b) return b;
  const rel = path.relative(GAME, path.resolve(p)).split(path.sep).join('/'); if (!rel || rel.startsWith('..') || rel.startsWith('PMS/')) return null;
  for (const id of PMS.installed) { const f = path.join(PMS_DIR, id, ...rel.split('/')); let buf; try { buf = fs.readFileSync(f); } catch (e) { continue; }
    const want = PMS.lock && PMS.lock[id] && PMS.lock[id][rel];
    if (PMS.lock && want !== crypto.createHash('sha256').update(buf).digest('hex')) { log('[pms] ' + id + '/' + rel + ' does not match: not used'); continue; }
    return new Uint8Array(buf.buffer, buf.byteOffset, buf.length); }
  return null; }
function dataUrl(u) { const c = u.indexOf(','); const head = u.slice(5, c), body = u.slice(c + 1); const b64 = /;base64/i.test(head); const type = head.replace(/;.*$/, '');
  const buf = b64 ? Buffer.from(body, 'base64') : Buffer.from(decodeURIComponent(body), 'utf8'); return { type, bytes: new Uint8Array(buf.buffer, buf.byteOffset, buf.length) }; }
// ---- the page's world
const ctx = vm.createContext(vm.constants && vm.constants.DONT_CONTEXTIFY !== undefined ? vm.constants.DONT_CONTEXTIFY : {});
const G = ctx;   // with DONT_CONTEXTIFY the result is the page's own global object
const consoleOf = lvl => (...a) => log((lvl ? '[' + lvl + '] ' : '') + a.map(x => typeof x === 'string' ? x : x && x.stack ? x.stack : (() => { try { return JSON.stringify(x); } catch (e) { return String(x); } })()).join(' '));
const pageConsole = { log: consoleOf(''), info: consoleOf(''), debug: () => {}, warn: consoleOf('warn'), error: consoleOf('error'), trace: consoleOf('trace'), table: consoleOf(''), group() {}, groupCollapsed() {}, groupEnd() {}, time() {}, timeEnd() {}, timeLog() {}, count() {}, assert(c, ...a) { if (!c) consoleOf('assert')(...a); }, dir: consoleOf('') };
// storage: one JSON file per kind, written a moment after changes and when the game closes
const pending = new Map(); let saveTimer = null;
function storageSave(name, map) { pending.set(name, map); if (!saveTimer) saveTimer = setTimeout(flushStorage, 800); }
// Crash-safe: each file carries its own SHA-256 (the "__pws" entry, so it stays plain JSON that older versions still
// read), is written to a temporary file, flushed to the disk (fsync), then renamed over the old one in one step; the last
// good copies are kept (name.1.json … name.5.json, a new one at most every 2 minutes). Loading checks the hash; a torn or
// damaged file falls back to the newest good copy.
function durableWrite(f, data) { const tmp = f + '.tmp'; const fd = fs.openSync(tmp, 'w'); try { fs.writeSync(fd, data); fs.fsyncSync(fd); } finally { fs.closeSync(fd); }
  fs.renameSync(tmp, f); if (process.platform !== 'win32') { try { const d = fs.openSync(path.dirname(f), 'r'); fs.fsyncSync(d); fs.closeSync(d); } catch (e) {} } }
const sha256 = t => crypto.createHash('sha256').update(t).digest('hex');
function sealText(json) { const h = '{"__pws":"' + sha256(json) + '"'; return json === '{}' ? h + '}' : h + ',' + json.slice(1); }
function openText(txt) { if (txt == null) return null; let o; try { o = JSON.parse(txt); } catch (e) { return null; } if (!o || typeof o !== 'object') return null;
  if (!('__pws' in o)) return o; const h = o.__pws; delete o.__pws; return sha256(JSON.stringify(o)) === h ? o : null; }
const bakAt = new Map();
function storageWrite(name, json) { const f = path.join(DATA, name + '.json');
  // keep the copy that is there now (if it is good) as a backup, at most every 2 minutes
  try { const now = Date.now(); if (fs.existsSync(f) && now - (bakAt.get(name) || 0) > 120000) { let cur = null; try { cur = fs.readFileSync(f, 'utf8'); } catch (e) {} if (openText(cur) != null) { for (let i = 4; i >= 1; i--) { const a = path.join(DATA, name + '.' + i + '.json'); if (fs.existsSync(a)) fs.renameSync(a, path.join(DATA, name + '.' + (i + 1) + '.json')); } fs.copyFileSync(f, path.join(DATA, name + '.1.json')); } bakAt.set(name, now); } } catch (e) { log('storage backup: ' + e.message); }
  durableWrite(f, sealText(json)); }
function flushStorage() { saveTimer = null; for (const [name, map] of pending) { try { storageWrite(name, JSON.stringify(Object.fromEntries(map))); } catch (e) { log('storage: ' + e.message); } } pending.clear(); }
function storageLoad(name) { const rd = f => { try { return fs.readFileSync(f, 'utf8'); } catch (e) { return null; } };
  const main = rd(path.join(DATA, name + '.json')); let o = openText(main);
  if (o == null) for (let i = 1; i <= 5 && o == null; i++) { o = openText(rd(path.join(DATA, name + '.' + i + '.json'))); if (o != null) { log('[storage] ' + name + ': the file was damaged, restored the backup ' + i); try { if (main != null) fs.copyFileSync(path.join(DATA, name + '.json'), path.join(DATA, name + '.damaged-' + Date.now() + '.json')); } catch (e) {} } }
  return o; }
// the world journal (write-ahead log): the game appends each change as one line; lines reach the disk within ~0.3 s
// (fsync), so a crash or power cut loses at most that; a torn last line is dropped when it is read back
const JDIR = path.join(DATA, 'journal'); const jFd = new Map(); let jDirty = new Set(), jTimer = null;
const jFile = k => path.join(JDIR, String(k).replace(/[^\w.\-]/g, '_') + '.wal');
function jSync() { jTimer = null; for (const k of jDirty) { const fd = jFd.get(k); if (fd != null) { try { fs.fsyncSync(fd); } catch (e) {} } } jDirty.clear(); }
const journal = {
  append(k, line) { try { let fd = jFd.get(k); if (fd == null) { fs.mkdirSync(JDIR, { recursive: true }); fd = fs.openSync(jFile(k), 'a'); jFd.set(k, fd); }
    fs.writeSync(fd, String(line).replace(/\n/g, ' ') + '\n'); jDirty.add(k); if (!jTimer) jTimer = setTimeout(jSync, 300); return true; } catch (e) { log('journal: ' + e.message); return false; } },
  read(k) { try { const t = fs.readFileSync(jFile(k), 'utf8'); const i = t.lastIndexOf('\n'); return i < 0 ? '' : t.slice(0, i); } catch (e) { return ''; } },
  drop(k) { const fd = jFd.get(k); if (fd != null) { try { fs.closeSync(fd); } catch (e) {} jFd.delete(k); } jDirty.delete(k); try { fs.rmSync(jFile(k), { force: true }); } catch (e) {} },
  list() { try { return fs.readdirSync(JDIR).filter(f => f.endsWith('.wal')).map(f => f.slice(0, -4)); } catch (e) { return []; } } };
// workers: Node threads; the worker's code runs as the thread's own global script (self = the global)
function worker(src, onMsg, onErr) { const w = new ThreadWorker(path.join(HERE, 'worker.js'), { workerData: { src } });
  w.on('message', d => { try { onMsg(d); } catch (e) { log(e); } }); w.on('error', e => { log('worker: ' + (e && e.stack || e)); try { onErr(e); } catch (er) {} }); w.unref && 0;
  return { post: (d, tr) => { try { w.postMessage(d, tr || []); } catch (e) { w.postMessage(d); } }, terminate: () => w.terminate() }; }
// IndexedDB: databases of object stores, kept in files
function indexedDBHost(adopt) {
  const dir = path.join(DATA, 'idb'); fs.mkdirSync(dir, { recursive: true }); const dbs = new Map();
  const file = name => path.join(dir, encodeURIComponent(name) + '.v8');
  const load = name => { let d = dbs.get(name); if (d) return d; d = { version: 0, stores: new Map() }; try { const raw = v8.deserialize(fs.readFileSync(file(name))); d.version = raw.version; for (const [k, v] of raw.stores) d.stores.set(k, new Map(v)); } catch (e) {} dbs.set(name, d); return d; };
  const save = name => { const d = dbs.get(name); if (!d) return; clearTimeout(d.t); d.t = setTimeout(() => { try { durableWrite(file(name), v8.serialize({ version: d.version, stores: [...d.stores].map(([k, m]) => [k, [...m]]) })); } catch (e) { log('idb: ' + e.message); } }, 500); };
  const req = () => { const r = { result: undefined, error: null, readyState: 'pending', onsuccess: null, onerror: null, onupgradeneeded: null, onblocked: null, _ls: {}, addEventListener(t, f) { (this._ls[t] || (this._ls[t] = [])).push(f); }, removeEventListener() {} };
    r._fire = (t, extra) => { const e = Object.assign({ type: t, target: r, currentTarget: r }, extra || {}); if (r['on' + t]) r['on' + t](e); for (const f of r._ls[t] || []) f(e); }; return r; };
  const later = f => setImmediate(() => { try { f(); } catch (e) { log(e); } });
  function makeDb(name) { const d = load(name);
    const db = { name, get version() { return d.version; }, objectStoreNames: { contains: n => d.stores.has(n), get length() { return d.stores.size; }, item: i => [...d.stores.keys()][i] },
      createObjectStore(n) { if (!d.stores.has(n)) d.stores.set(n, new Map()); save(name); return storeOf(n, null); }, deleteObjectStore(n) { d.stores.delete(n); save(name); }, close() {}, onversionchange: null, addEventListener() {},
      transaction(names, mode) { const tx = { mode: mode || 'readonly', error: null, oncomplete: null, onerror: null, onabort: null, db, _n: 0, _ls: {}, addEventListener(t, f) { (this._ls[t] || (this._ls[t] = [])).push(f); },
          objectStore: n => storeOf(n, tx), abort() {}, commit() {} };
        tx._done = () => later(() => { if (tx.mode !== 'readonly') save(name); const e = { type: 'complete', target: tx }; if (tx.oncomplete) tx.oncomplete(e); for (const f of tx._ls.complete || []) f(e); }); later(() => { if (!tx._n) tx._done(); }); return tx; } };
    const keyOf = k => typeof k === 'object' ? JSON.stringify(k) : typeof k + ':' + k;
    function storeOf(n, tx) { const m = () => { let s = d.stores.get(n); if (!s) { s = new Map(); d.stores.set(n, s); } return s; };
      const op = f => { const r = req(); if (tx) tx._n++; later(() => { try { r.result = f(); r.readyState = 'done'; r._fire('success'); } catch (e) { r.error = e; r._fire('error'); } if (tx && --tx._n === 0) tx._done(); }); return r; };
      return { name: n, put: (v, k) => op(() => { m().set(keyOf(k), [k, v]); return k; }), add: (v, k) => op(() => { m().set(keyOf(k), [k, v]); return k; }), get: k => op(() => { const e = m().get(keyOf(k)); return e ? adopt(e[1]) : undefined; }),
        delete: k => op(() => { m().delete(keyOf(k)); }), clear: () => op(() => { m().clear(); }), count: () => op(() => m().size), getAll: () => op(() => [...m().values()].map(e => adopt(e[1]))), getAllKeys: () => op(() => [...m().values()].map(e => e[0])),
        getKey: k => op(() => m().has(keyOf(k)) ? k : undefined), openCursor: () => { const r = req(); const list = [...m().values()]; let i = 0; if (tx) tx._n++; const step = () => later(() => { if (i < list.length) { const [k, v] = list[i]; r.result = { key: k, primaryKey: k, value: adopt(v), continue() { i++; step(); }, delete() { m().delete(keyOf(k)); } }; } else { r.result = null; if (tx && --tx._n === 0) tx._done(); } r._fire('success'); }); step(); return r; },
        createIndex() { return {}; }, index() { return this; } }; }
    return db; }
  return { open(name, ver) { const r = req(); later(() => { const d = load(name); const db = makeDb(name); r.result = db; if (ver && ver > d.version) { const old = d.version; d.version = ver; r.transaction = db.transaction([], 'versionchange'); r._fire('upgradeneeded', { oldVersion: old, newVersion: ver }); save(name); } r.readyState = 'done'; r._fire('success'); }); return r; },
    deleteDatabase(name) { const r = req(); dbs.delete(name); try { fs.unlinkSync(file(name)); } catch (e) {} later(() => r._fire('success')); return r; }, databases: () => Promise.resolve([...dbs.keys()].map(name => ({ name }))), cmp: (a, b) => a < b ? -1 : a > b ? 1 : 0 }; }
let quitting = false;
function quitPage() { if (quitting) return; quitting = true; try { if (G.__pwOnQuit) G.__pwOnQuit(); for (const t of ['beforeunload', 'pagehide', 'unload']) G.dispatchEvent(new G.Event(t)); G.document && G.document.dispatchEvent(new G.Event('visibilitychange')); } catch (e) { log(e); } flushStorage(); jSync();
  // leaving the game from Premium Games: it says so first and keeps its window a moment while Premium Games fades the screen to
  // black over it; then the window closes (and the black fades away over the store)
  const evf = process.env.PREMIUM_GAMES_EVENTS, close = () => { N.quit();
    const after = deskHost && deskHost.after ? Promise.race([Promise.resolve().then(() => deskHost.after()).catch(() => {}), new Promise(r => setTimeout(r, 12000))]) : Promise.resolve(); after.then(() => setTimeout(() => hardExit(G.__pwExitCode || 0), 50)); };
  if (evf && G.__pwExitCode !== 75) { try { fs.appendFileSync(evf, 'quit\n'); } catch (e) {} setTimeout(close, 650); } else close(); }
// The program must really end when the game closes. Ending could hang inside a native add-on's threads (online play), leaving
// a copy with no window that Premium Games still saw as the game and that held its files, so updates couldn't go in. Online
// play is shut first; a normal close ends the program at once.
function hardExit(code) {
  // everything is saved by now. A normal close ends this program on the spot (no helper window, nothing left to hang);
  // only a restart asked by the game (75) needs its exit code, and it shuts online play first
  if (code !== 75 && process.platform === 'win32') { try { process.kill(process.pid, 'SIGKILL'); } catch (e) {} }
  try { for (const k of Object.keys(require.cache || {})) if (/node-datachannel/.test(k)) { const m = require.cache[k].exports; if (m && typeof m.cleanup === 'function') { m.cleanup(); break; } } } catch (e) {}
  process.exit(code); }
const host = {
  console: pageConsole, log: s => log(s), t0: N.now(), prof: !!process.env.PW_PROF, glDebug: !!process.env.PW_GLDEBUG, version: require(path.join(HERE, 'package.json')).version, cpus: Math.max(2, os.cpus().length), pageUrl: PAGE_URL, dataDir: DATA,
  setTimeout, setInterval, clearTimeout: h => { clearTimeout(h); clearInterval(h); },
  web: { TextEncoder, TextDecoder, URL, URLSearchParams, AbortController, AbortSignal, Headers, Request, Response, FormData, BroadcastChannel, MessageChannel, MessagePort, File: globalThis.File, Blob, WebSocket: globalThis.WebSocket, DOMException, structuredClone, CompressionStream: globalThis.CompressionStream, DecompressionStream: globalThis.DecompressionStream, ReadableStream, WritableStream: globalThis.WritableStream, TransformStream: globalThis.TransformStream, crypto: globalThis.crypto },
  atob: s => Buffer.from(s, 'base64').toString('latin1'), btoa: s => Buffer.from(s, 'latin1').toString('base64'), b64: u8 => Buffer.from(u8.buffer, u8.byteOffset, u8.byteLength).toString('base64'),
  utf8: s => { const b = Buffer.from(s, 'utf8'); return new G.Uint8Array(b.buffer.slice(b.byteOffset, b.byteOffset + b.length)); }, utf8decode: u8 => Buffer.from(u8.buffer, u8.byteOffset, u8.byteLength).toString('utf8'),
  randomFill: a => { crypto.randomFillSync(a); return a; }, uuid: () => crypto.randomUUID(),
  readUrl: u => { if (/^data:/.test(u)) return dataUrl(u).bytes; const p = localPath(u); return p ? readFile(p) : null; }, localPath, readFile, dataUrl, fetch: (u, o) => fetch(u, o),
  storageLoad, storageSave, storageFlush: () => { clearTimeout(saveTimer); flushStorage(); }, journal, screenSize: () => { const s = N.size(); return [Math.max(s[0], 1920), Math.max(s[1], 1080)]; },
  navigate: u => { if (/^https?:/.test(u) && !localPath(u)) N.openUrl(u); else host.reload(); }, reload: () => { flushStorage(); log('reload'); relaunch(); }, quit: quitPage, quitPage,
  dialog: (kind, msg, def) => { if (kind === 'alert') { N.messageBox(0, meta.title || '', msg); return undefined; } if (kind === 'confirm') return N.messageBox(1, meta.title || '', msg); return N.promptBox(meta.title || '', msg, def == null ? '' : String(def)); },
  openFiles: (desc, pats, many) => N.openFiles(desc || '', pats || '', !!many),
  worker, indexedDB: adopt => indexedDBHost(adopt),
  rtc: () => { let P; try { P = require(path.join(HERE, 'node_modules', 'node-datachannel', 'polyfill')); } catch (e) { try { P = require('node-datachannel/polyfill'); } catch (e2) { log('webrtc: ' + e2.message); return null; } }
    // what the page hands in (settings, descriptions, candidates) is made in the page's own world: copied into this one first,
    // or libdatachannel can't read it (IceServer config error: bad_cast / invalid media description)
    const own = v => v == null || typeof v !== 'object' ? v : JSON.parse(JSON.stringify(v));
    class PC extends P.RTCPeerConnection { constructor(cfg) { super(own(cfg)); }
      createDataChannel(label, o) { return super.createDataChannel(String(label), own(o)); }
      setLocalDescription(d) { return super.setLocalDescription(own(d)); } setRemoteDescription(d) { return super.setRemoteDescription(own(d)); }
      addIceCandidate(c) { return super.addIceCandidate(own(c)); } setConfiguration(c) { return super.setConfiguration ? super.setConfiguration(own(c)) : undefined; } }
    return Object.assign({}, P, { RTCPeerConnection: PC }); },
  download: (href, name) => { try { let bytes; const b = G.__blobs.get(href); if (b) bytes = b._bytesSync(); else if (/^data:/.test(href)) bytes = dataUrl(href).bytes; if (!bytes) return; const dir = path.join(os.homedir(), 'Downloads'); fs.mkdirSync(dir, { recursive: true }); fs.writeFileSync(path.join(dir, name || 'download'), bytes); log('saved ' + path.join(dir, name)); } catch (e) { log(e); } },
};
function relaunch() { if (process.env.PREMIUM_GAMES === '1') { G.__pwExitCode = 75; quitPage(); return; }   // Premium Games starts it again (code 75) so it stays tracked
  const { spawn } = require('child_process'); let sea = false; try { sea = require('node:sea').isSea(); } catch (e) {} const c = spawn(process.execPath, sea ? args : process.argv.slice(1), { detached: true, stdio: 'ignore' }); c.unref(); quitPage(); }
G.__pw = N; G.__host = host;
// the game's own desktop side (game.json "host": a Node module next to the game) — e.g. BLOCKFALL's TVDESK
const deskHost = meta.host ? (() => { try { return require(path.join(GAME, meta.host))({ G, N, vm, ctx, log, DATA, quit: quitPage, rtRequire: require, falcon: FALCON ? { secret: crypto.createHash('sha256').update(FALCON.key).update('ticket').digest(), test: FALCON.test } : null }); } catch (e) { log('[host] ' + (e && e.stack || e)); return null; } })() : null;
if (deskHost && deskHost.query) { PAGE_URL += deskHost.query; host.pageUrl = PAGE_URL; }
const run = (file, code) => vm.runInContext(code === undefined ? fs.readFileSync(file, 'utf8') : code, ctx, { filename: file });
for (const f of ['glenums.js', 'dom.js', 'selectors.js', 'css.js', 'canvas.js', 'webgl.js', 'layout.js', 'paint.js', 'svg.js', 'forms.js', 'audio.js', 'net.js', 'env.js']) { const p = path.join(HERE, f); if (fs.existsSync(p)) run(p); }
// fonts the game ships, then the runtime's own fallbacks
for (const f of meta.fonts || []) N.fontLoad(f.family, f.weight || 400, f.style === 'italic', path.join(GAME, f.file));
// the system's fonts, like the browser uses them (Windows: Chrome's defaults; emoji and symbols from Segoe UI Emoji / Symbol)
const SYS = process.platform === 'win32' ? path.join(process.env.WINDIR || 'C:\\Windows', 'Fonts') : null;
const sysFont = (fam, w, it, file) => { if (!SYS) return false; const p = path.join(SYS, file); if (!fs.existsSync(p)) return false; N.fontLoad(fam, w, it, p); return true; };
if (SYS) {
  for (const [fam, list] of [['sans-serif', [[400, 0, 'arial.ttf'], [700, 0, 'arialbd.ttf'], [400, 1, 'ariali.ttf'], [700, 1, 'arialbi.ttf']]], ['arial', [[400, 0, 'arial.ttf'], [700, 0, 'arialbd.ttf']]],
    ['system-ui', [[400, 0, 'segoeui.ttf'], [300, 0, 'segoeuil.ttf'], [600, 0, 'seguisb.ttf'], [700, 0, 'segoeuib.ttf'], [900, 0, 'seguibl.ttf'], [400, 1, 'segoeuii.ttf']]], ['segoe ui', [[400, 0, 'segoeui.ttf'], [600, 0, 'seguisb.ttf'], [700, 0, 'segoeuib.ttf']]],
    ['serif', [[400, 0, 'times.ttf'], [700, 0, 'timesbd.ttf']]], ['times new roman', [[400, 0, 'times.ttf'], [700, 0, 'timesbd.ttf']]], ['monospace', [[400, 0, 'consola.ttf'], [700, 0, 'consolab.ttf']]], ['consolas', [[400, 0, 'consola.ttf'], [700, 0, 'consolab.ttf']]],
    ['courier new', [[400, 0, 'cour.ttf'], [700, 0, 'courbd.ttf']]], ['tahoma', [[400, 0, 'tahoma.ttf'], [700, 0, 'tahomabd.ttf']]], ['segoe ui emoji', [[400, 0, 'seguiemj.ttf']]], ['segoe ui symbol', [[400, 0, 'seguisym.ttf']]]])
    for (const [w, it, file] of list) sysFont(fam, w, !!it, file);
  for (const file of ['segoeui.ttf', 'seguisym.ttf', 'seguiemj.ttf', 'tahoma.ttf', 'arial.ttf', 'msyh.ttc', 'malgun.ttf', 'nirmala.ttf']) sysFont('', 400, false, file);
}
for (const f of [['', 'Roboto-Medium.ttf'], ['', 'NotoSansArabic-Medium.ttf'], ['sans-serif', 'Roboto-Medium.ttf'], ['monospace', 'Roboto-Medium.ttf']]) { const p = path.join(HERE, 'fonts', f[1]); if (fs.existsSync(p)) N.fontLoad(f[0], 400, false, p); }
// elsewhere (tests on Linux): DejaVu for symbols, Noto for emoji outlines, when the system has them
if (!SYS) for (const p of ['/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', '/usr/share/fonts/truetype/noto/NotoSansSymbols2-Regular.ttf']) if (fs.existsSync(p)) N.fontLoad('', 400, false, p);
// ---- PMS for the game's code: window.PMS.has('music'), .list() (every part: id, name, size, installed), .request(id) opens
// Premium Games' PMS window on that part (to install it); the game starts again with it once it's in
{ const store = meta.store || meta.id || '', con = process.env.PREMIUM_CONSOLE === '1' || /[\\/]CONSOLE[\\/]games[\\/]/i.test(GAME + path.sep);   // the console's copy is the console's, however it was started
  const list = () => { const ids = new Set(PMS.installed); const seen = new Set(); const out = PMS.catalog.map(m => { seen.add(m.id); return { id: m.id, name: String(m.name || m.id), desc: String(m.desc || ''), size: +m.size || 0, required: !!m.required, installed: ids.has(m.id) }; });
    for (const id of ids) if (!seen.has(id)) out.push({ id, name: id, desc: '', size: 0, required: false, installed: true }); return out; };
  const open = (id, how) => { if (!store || process.platform !== 'win32') return false; try { require('child_process').spawn('explorer.exe', ['premiumstudio://pms/' + encodeURIComponent(store + (con ? '--console' : '')) + (id ? '/' + encodeURIComponent(String(id)) + (how ? '/' + how : '') : '')], { detached: true, stdio: 'ignore', windowsHide: true }).unref(); return true; } catch (e) { return false; } };
  const api = { has: id => PMS.installed.includes(String(id)), installed: () => PMS.installed.slice(), list,
    request: id => open(id, ''),          // Premium Games' PMS window on that part
    install: id => open(id, 'install'),   // download it now, while playing (like Halo MCC)
    remove: id => open(id, 'remove'),
    // the download Premium Games is doing for this game: {id, received, total, state: download|done|error, error}
    progress: () => { try { return JSON.parse(fs.readFileSync(path.join(PMS_DIR, '.progress.json'), 'utf8')); } catch (e) { return null; } },
    // free space on the disk the game's parts go to (bytes), for the game's own screens
    free: () => { try { const st = fs.statfsSync(fs.existsSync(PMS_DIR) ? PMS_DIR : GAME); return st.bavail * st.bsize; } catch (e) { return 0; } } };
  Object.defineProperty(G, 'PMS', { value: Object.freeze(api), enumerable: false, configurable: false, writable: false });
  log('[pms] parts in: ' + (PMS.installed.join(', ') || 'none'));
  // a part that arrives (or goes) while the game runs is there at once: no restart. The game hears "pms:change".
  setInterval(() => { const now = pmsScan(); if (now.join() === PMS.installed.join()) return;
    const added = now.filter(x => !PMS.installed.includes(x)), removed = PMS.installed.filter(x => !now.includes(x));
    PMS.installed = now; log('[pms] now: ' + (now.join(', ') || 'none'));
    try { const e = new G.Event('pms:change'); e.added = added; e.removed = removed; G.dispatchEvent(e); } catch (e) { log(e); } }, 1000).unref(); }
// ---- the page
const pageFile = path.join(GAME, meta.page || 'play/index.html');
run('page-setup', `(() => { const d = new Document(); globalThis.document = d; d.ownerDocument = null; __dom.parseDocument(${JSON.stringify(Buffer.from(readFile(pageFile) || '').toString('utf8'))}, d);
  const fix = n => { for (const c of n.childNodes) { c.ownerDocument = d; fix(c); } }; fix(d); __css.uaSheet(); __pwResize(); })();`);
// styles in document order
run('page-styles', '__pwStylesChanged()');
// scripts in order (classic scripts; module scripts too, run as scripts), then the load events
G.__pwRunScript = el => { const t = (el.getAttribute('type') || '').trim(); if (t && !/^(text\/javascript|application\/javascript|module|text\/ecmascript)$/i.test(t)) return;
  const src = el.getAttribute('src'); let code, name; if (src) { const u = new URL(src, PAGE_URL).href; const b = host.readUrl(u); if (!b) { log('missing script ' + src); setTimeout(() => el.dispatchEvent(new G.Event('error')), 0); return; } code = host.utf8decode(b); name = u; } else { code = el.textContent; name = 'inline-script'; }
  G.document.currentScript = el; try { vm.runInContext(code, ctx, { filename: name }); } catch (e) { log('[error] ' + (e && e.stack || e)); } G.document.currentScript = null; if (src) setTimeout(() => el.dispatchEvent(new G.Event('load')), 0); };
(async () => {
if (deskHost && deskHost.before) { try { await Promise.race([deskHost.before(), new Promise(r => setTimeout(r, 15000))]); } catch (e) { log(e); } }
const t0 = Date.now();
run('page-scripts', `(() => { const d = document; let el; while ((el = [...d.querySelectorAll('script')].find(s => !s._ran))) { el._ran = true; __pwRunScript(el); } d._live = true; d.readyState = 'interactive'; d.dispatchEvent(new Event('readystatechange')); d.dispatchEvent(new Event('DOMContentLoaded', { bubbles: true })); })();`);
log('page ready in ' + (Date.now() - t0) + ' ms');
setTimeout(() => { try { G.document.readyState = 'complete'; G.document.dispatchEvent(new G.Event('readystatechange')); G.dispatchEvent(new G.Event('load')); } catch (e) { log(e); } }, 0);
if (deskHost && deskHost.started) try { deskHost.started(); } catch (e) { log(e); }
// Falcon's watch: no debugger or inspector may join the running game (a sealed build only)
if (FALCON && !FALCON.test) { const ins = require('inspector');
  const bad = why => { log('[falcon] ' + why); try { flushStorage(); } catch (e) {} N.messageBox(0, 'Falcon', 'اكتشفنا أداة تعديل أو تصحيح شغالة على اللعبة، فتسكّرت. سكّر الأداة وافتح اللعبة من جديد.'); process.exit(3); };
  setInterval(() => { try { if (ins.url()) bad('inspector'); } catch (e) {} if (N.falconCheck && N.falconCheck()) bad('debugger'); }, 2000).unref(); }
// ---- frames: as fast as the screen shows them (present waits for it); timers and worker messages run in between
const drive = opt('--drive') ? require(path.join(HERE, 'drive.js'))(opt('--drive'), { G, N, ctx, log, vm }) : null;
let frames = 0;
// PW_CPUPROF=from:to:file — a CPU profile of those frames (tests)
const cpuProf = process.env.PW_CPUPROF ? (() => { const [a, b, f] = process.env.PW_CPUPROF.split(':'); const ins = require('inspector'); const ss = new ins.Session(); ss.connect(); return { a: +a, b: +b, f, ss }; })() : null;
// Premium Games covers the screen in black while a game opens: the third frame shown tells it the window is open (it fades out)
function pwShown() { const f = process.env.PREMIUM_GAMES_EVENTS; if (f) try { fs.appendFileSync(f, 'ready\n'); } catch (e) {} }
function frame() { if (quitting) return; if (cpuProf) { if (frames === cpuProf.a) { cpuProf.ss.post('Profiler.enable'); cpuProf.ss.post('Profiler.start'); } if (frames === cpuProf.b) cpuProf.ss.post('Profiler.stop', (e, r) => { if (!e) fs.writeFileSync(cpuProf.f, JSON.stringify(r.profile)); }); }
  global.__pwLastFrame = Date.now(); try { if (drive) drive.before(frames); G.__pwFrame(); if (drive) drive.after(frames); } catch (e) { log('[frame] ' + (e && e.stack || e)); } frames++; if (frames === 3) pwShown(); if (G.__pwFrameMs && !drive) N.waitFrame(G.__pwFrameMs); setImmediate(frame); }
setImmediate(frame);
})();
process.on('uncaughtException', e => log('[uncaught] ' + (e && e.stack || e)));
process.on('unhandledRejection', e => log('[unhandled] ' + (e && e.stack || e)));
