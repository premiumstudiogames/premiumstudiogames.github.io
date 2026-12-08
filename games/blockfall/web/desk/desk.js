// BLOCK I on Premium Engine: what the game's Windows app gave it (window.TVDESK), here from the same code:
// net.js (host / join / LAN), servers.js (servers, the Premium Games account), premium.js (cloud saves, trophies, Premium
// Games' close / focus), preload.js (TVDESK itself). They were written for Electron; a small Electron here runs them
// (ipcMain / ipcRenderer in one process, the page as the one window).
'use strict';
const fs = require('fs'), path = require('path'), Module = require('module'), os = require('os');
module.exports = function desk({ G, N, vm, ctx, log, DATA, quit, rtRequire }) {
  const GAMEDIR = DATA;   // premium_account.json comes from the Premium Games app
  const readJSON = f => { try { return JSON.parse(fs.readFileSync(f, 'utf8')); } catch (e) { return null; } };
  // ---- ipc in one process
  const handlers = new Map(), ons = new Map(), pageLs = new Map();
  const WC = { id: 1, isDestroyed: () => false, isLoading: () => !G.document || G.document.readyState === 'loading',
    send: (ch, ...a) => { for (const f of pageLs.get(ch) || []) { try { f({ sender: WC }, ...a.map(x => G.__adopt ? G.__adopt(x) : x)); } catch (e) { log(e); } } },
    executeJavaScript: code => new Promise((res, rej) => { try { res(vm.runInContext(code, ctx)); } catch (e) { rej(e); } }), setAudioMuted() {}, on() {}, once() {} };
  const WIN = { webContents: WC, isDestroyed: () => false, isVisible: () => true, isMinimized: () => false, restore() {}, show() {}, focus() {}, setAlwaysOnTop() {}, once(ev, f) { if (ev === 'closed') closedFs.push(f); }, close: () => quit(), destroy() {} };
  const closedFs = []; G.__pwOnQuit = () => { for (const f of closedFs) try { f(); } catch (e) {} };
  const ipcMain = { handle: (ch, f) => handlers.set(ch, f), on: (ch, f) => { if (!ons.has(ch)) ons.set(ch, []); ons.get(ch).push(f); }, removeHandler: ch => handlers.delete(ch) };
  const ipcRenderer = { invoke: async (ch, ...a) => { const f = handlers.get(ch); if (!f) throw new Error('no handler ' + ch); return f({ sender: WC }, ...a); },
    send: (ch, ...a) => { for (const f of ons.get(ch) || []) { try { f({ sender: WC }, ...a); } catch (e) { log(e); } } },
    on: (ch, f) => { if (!pageLs.has(ch)) pageLs.set(ch, []); pageLs.get(ch).push(f); } };
  const app = { getPath: n => n === 'appData' ? (process.env.APPDATA || path.join(os.homedir(), '.config')) : n === 'temp' ? os.tmpdir() : n === 'userData' ? DATA : n === 'desktop' ? path.join(os.homedir(), 'Desktop') : DATA,
    isPackaged: true, exit: () => quit(), quit: () => quit(), on() {} };
  const electron = { app, ipcMain, ipcRenderer, BrowserWindow: { getAllWindows: () => [WIN], fromWebContents: () => WIN }, shell: { openExternal: u => { N.openUrl(String(u)); return Promise.resolve(); } },
    contextBridge: { exposeInMainWorld: (name, api) => { G[name] = api; } }, dialog: { showMessageBox: async o => ({ response: N.messageBox(1, o.title || '', (o.message || '') + '\n' + (o.detail || '')) ? 0 : 1 }) } };
  let wsPath = null; try { wsPath = rtRequire.resolve('ws'); } catch (e) {}
  const load0 = Module._load; Module._load = function (req, parent, isMain) { if (req === 'electron') return electron; if (req === 'ws' && wsPath) return load0.call(this, wsPath, parent, isMain); return load0.apply(this, arguments); };
  // ---- the main process side, like the game's Windows app
  const NETM = require('./net'); NETM.setupIPC(ipcMain, () => WIN);
  const SRV = require('./servers')(ipcMain, { GAMEDIR });
  const PSI = require('./premium')({ SRV, GAMEDIR, getWin: () => WIN, getGame: () => WIN, app, dev: false });
  // جزر المبدعين أونلاين: publish an island, list everyone's, fetch one to play (answers are JSON strings)
  const ISLN = require('./islands')({ SRV }); G.BFISL = { list: () => ISLN.list(), get: id => ISLN.get(String(id)), remove: id => ISLN.remove(String(id)), publish: (meta, json, old) => ISLN.publish(String(meta), String(json), old ? String(old) : ''), me: () => ISLN.me() };
  const MODN = require('./islands')({ SRV, kind: 'blockfall-mod' }); G.BFMOD = { list: () => MODN.list(), get: id => MODN.get(String(id)), remove: id => MODN.remove(String(id)), publish: (meta, json, old) => MODN.publish(String(meta), String(json), old ? String(old) : ''), me: () => MODN.me() };
  ipcMain.on('tv-quit', () => quit()); ipcMain.on('game-exit', () => quit());
  ipcMain.on('game-fullscreen', (e, on) => N.fullscreen(!!on)); ipcMain.on('tv-fullscreen', (e, on) => N.fullscreen(!!on));
  // the edition: the best one the player owns on Premium Games
  const owned = () => { const a = (SRV.rawAccount() || {}).owned || {}; const o = a.blockfall || a['blockfall-pge'] || []; return ['gold', 'std', 'demo'].find(e => o.includes(e)) || 'demo'; };
  // developer mode: for players who have the Developer edition; on/off is kept next to the game's data and applies when the game starts
  const DEVF = path.join(DATA, 'devmode.json');
  const devOwned = () => (((SRV.rawAccount() || {}).owned || {})['blockfall-dev'] || []).length > 0;
  const devOn = () => devOwned() && !!(readJSON(DEVF) || {}).on;
  const edition = () => devOn() ? 'dev' : owned();
  ipcMain.handle('bf-devmode', (e, on) => { if (on != null && devOwned()) { try { fs.mkdirSync(DATA, { recursive: true }); fs.writeFileSync(DEVF, JSON.stringify({ on: !!on })); } catch (er) {} } return { own: devOwned(), on: devOn() }; });
  ipcMain.handle('ps-editions', () => ({ owned: [owned()], names: { demo: 'Demo', std: 'Standard', gold: 'Gold' }, current: owned(), fromStudio: !!(SRV.account() || {}).username, devLauncher: false }));
  ipcMain.handle('launcher-variant', () => ({ dev: false, brand: 'BLOCK I' }));
  for (const ch of ['srv-start', 'srv-stop', 'srv-local', 'srv-boot', 'srv-save', 'srv-running', 'game-running', 'cdn-installed', 'cdn-info']) if (!handlers.has(ch)) handlers.set(ch, () => ch === 'srv-local' || ch === 'srv-running' ? null : { ok: false, err: 'من تطبيق Premium Games' });
  // ---- the page side: the app's preload gives the page TVDESK
  const pre = fs.readFileSync(path.join(__dirname, 'preload.js'), 'utf8');
  const nick = () => { const a = SRV.account() || {}; return a.username || process.env.PREMIUM_GAMES_USER || 'Player'; };
  new Function('require', 'process', 'location', pre)(r => r === 'electron' ? electron : require(r), { platform: 'win32' }, { search: '?nick=' + encodeURIComponent(nick()) + '&ed=' + edition() });
  // cloud saves come before the game reads its storage; trophies while it runs; saves go up when it closes
  return { query: '?nick=' + encodeURIComponent(nick()) + '&ed=' + edition() + (process.env.PREMIUM_CONSOLE === '1' ? '&console=1' : ''),
    before: () => PSI.beforeGame(), started: () => { PSI.startTick(() => WIN); trophies(); setInterval(trophies, 20000); }, after: () => { trophies(); return PSI.afterGame(); } };
  // trophies earned in the game also go to Premium Games for this edition (its events file: "trophy <id>" lines)
  function trophies() { const ev = process.env.PREMIUM_GAMES_EVENTS; if (!ev) return; let tro = {}; try { tro = JSON.parse(G.localStorage.getItem('qitaa-settings') || '{}').tro || {}; } catch (e) { return; }
    const sent = trophies.sent || (trophies.sent = new Set()); const lines = Object.keys(tro).filter(k => /^[A-Za-z0-9_-]{1,40}$/.test(k) && !sent.has(k)); if (!lines.length) return;
    try { fs.appendFileSync(ev, lines.map(k => 'trophy ' + k + '\n').join('')); for (const k of lines) sent.add(k); } catch (e) {} }
};
