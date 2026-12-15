// BLOCK I on Premium Engine: what the game's Windows app gave it (window.TVDESK), here from the same code:
// net.js (host / join / LAN), servers.js (servers, the Premium Games account), premium.js (cloud saves, trophies, Premium
// Games' close / focus), preload.js (TVDESK itself). They were written for Electron; a small Electron here runs them
// (ipcMain / ipcRenderer in one process, the page as the one window).
'use strict';
const fs = require('fs'), path = require('path'), Module = require('module'), os = require('os');
module.exports = function desk({ G, N, vm, ctx, log, DATA, quit, rtRequire, falcon }) {
  const GAMEDIR = DATA;
  if (process.env.BF_PEEROPTS) { try { G.__PEEROPTS = JSON.parse(process.env.BF_PEEROPTS); } catch (e) {} }   // tests: a local connection server   // premium_account.json comes from the Premium Games app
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
  const TICKET = require('./falcon')({ falcon, DATA, log });   // Falcon: editions checked with Premium Games (sealed builds)
  const SRV = require('./servers')(ipcMain, { GAMEDIR, ticket: TICKET });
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
  // ---- versions: the list of the game's versions; picking one closes the game and Premium Games puts that version in, then opens it
  const EVF = process.env.PREMIUM_GAMES_EVENTS || '';
  const VURL = process.env.BF_VERSIONS_URL || 'https://raw.githubusercontent.com/premiumstudiogames/premiumstudiogames.github.io/main/games/blockfall/dist/versions.json';
  ipcMain.handle('bf-versions', async () => { let list = null, err = '';
    try { const r = await fetch(VURL + (VURL.includes('?') ? '&' : '?') + 't=' + Date.now(), { cache: 'no-store' }); if (!r.ok) throw new Error('HTTP ' + r.status); const j = await r.json(); list = Array.isArray(j.versions) ? j.versions : []; }
    catch (e) { err = 'ما قدرت أجيب قائمة الإصدارات، تأكد من الإنترنت'; }
    return { list, err, current: process.env.PREMIUM_GAMES_VERSION || '', auto: process.env.PREMIUM_GAMES_AUTOUPDATE !== '0', app: !!EVF }; });
  ipcMain.handle('bf-version-pick', (e, v, latest) => { v = String(v || '');
    if (!EVF) return { ok: false, err: 'افتح اللعبة من تطبيق Premium Games عشان تغيّر الإصدار' };
    if (!/^[0-9][0-9.\-]{2,19}$/.test(v)) return { ok: false, err: 'إصدار غلط' };
    try { fs.appendFileSync(EVF, 'version ' + v + (latest ? '' : ' noauto') + '\n'); } catch (err) { return { ok: false, err: 'ما قدرت أكلم Premium Games' }; }
    setTimeout(() => { G.__pwExitCode = 75; quit(); }, 400); return { ok: true }; });
  ipcMain.handle('bf-autoupdate', (e, on) => { if (!EVF) return { ok: false, err: 'افتح اللعبة من تطبيق Premium Games' };
    try { fs.appendFileSync(EVF, 'autoupdate ' + (on ? 1 : 0) + '\n'); process.env.PREMIUM_GAMES_AUTOUPDATE = on ? '1' : '0'; return { ok: true }; } catch (err) { return { ok: false, err: err.message }; } });
  // ---- servers on this PC: a server runs as a second copy of the game with no window (PW_HIDDEN), in its own data folder
  // (DATA/server). It stays on after you close the game, until you stop it. Its state is in DATA/server/running.json.
  const SDIR = process.env.PW_SERVER ? DATA : path.join(DATA, 'server'), RUNF = path.join(SDIR, 'running.json'), STOPF = path.join(SDIR, 'stop');
  const alive = pid => { try { process.kill(pid, 0); return true; } catch (e) { return e.code === 'EPERM'; } };
  const localSrv = () => { const r = readJSON(RUNF); if (!r || !((r.gpid && alive(r.gpid)) || (r.pid && alive(r.pid)))) return null; return { id: r.id, name: r.name, stopping: fs.existsSync(STOPF), restarts: r.restarts || 0 }; };
  if (!process.env.PW_SERVER) {
    let lastLocal = JSON.stringify(localSrv());
    setInterval(() => { const n = JSON.stringify(localSrv()); if (n !== lastLocal) { lastLocal = n; WC.send('srv-local', n === 'null' ? 'stopped' : 'started'); } }, 1500);
    ipcMain.handle('srv-start', async (e, id) => {
      if (localSrv()) return { ok: false, err: 'فيه سيرفر شغال على جهازك الحين، أوقفه أول' };
      const a = SRV.rawAccount(); if (!a || !a.username) return { ok: false, err: 'سجّل دخولك في Premium Games أول' };
      try { fs.mkdirSync(SDIR, { recursive: true }); fs.rmSync(STOPF, { force: true }); fs.rmSync(RUNF, { force: true });
        fs.copyFileSync(path.join(DATA, 'premium_account.json'), path.join(SDIR, 'premium_account.json')); } catch (err) { return { ok: false, err: 'ما قدرت أجهز مجلد السيرفر' }; }
      let sea = false; try { sea = require('node:sea').isSea(); } catch (er) {}
      // the same program and game; without the options of this window (its log, size, test script, data folder)
      const skip = new Set(['--drive', '--log', '--size', '--data']), rest = []; const av = process.argv.slice(2);
      for (let i = 0; i < av.length; i++) { if (skip.has(av[i])) { i++; continue; } if (av[i] === '--full') continue; rest.push(av[i]); }
      const args = (sea ? [] : [process.argv[1]]).concat(rest, ['--log', path.join(SDIR, 'log.txt')]);
      if (process.env.BF_SERVER_DRIVE) args.push('--drive', process.env.BF_SERVER_DRIVE);   // tests: a script for the server copy
      const env = Object.assign({}, process.env, { PW_SERVER: String(id), PW_HIDDEN: '1', PW_DATA: SDIR, PW_GUARD: '1', PREMIUM_GAMES: '0', PREMIUM_CONSOLE: '0' }); delete env.PREMIUM_GAMES_EVENTS;   // PW_GUARD: it runs under the guardian (restarts after a crash)
      try { const c = require('child_process').spawn(process.execPath, args, { detached: true, stdio: 'ignore', env, windowsHide: true }); c.unref();
        fs.writeFileSync(RUNF, JSON.stringify({ id: String(id), name: '', pid: c.pid, gpid: c.pid, at: Date.now() })); } catch (err) { return { ok: false, err: 'ما قدرت أشغل السيرفر: ' + err.message }; }
      // wait until it says it's up (or that it failed)
      for (let k = 0; k < 120; k++) { await new Promise(r => setTimeout(r, 500)); const r = readJSON(RUNF) || {};
        if (r.err) { fs.rmSync(RUNF, { force: true }); return { ok: false, err: r.err }; } if (r.up) return { ok: true }; if (!alive(r.gpid || r.pid)) return { ok: false, err: 'السيرفر وقف وهو يشتغل' }; }
      return { ok: true };
    });
    ipcMain.handle('srv-stop', () => { if (localSrv()) { try { fs.writeFileSync(STOPF, '1'); } catch (e) {} } return { ok: true }; });
    ipcMain.handle('srv-local', () => localSrv());
    // dual servers: this player keeps a crashed server's game going and takes the server over (when their rank allows it)
    ipcMain.handle('srv-adopt', async (e, sid) => { try { return await SRV.adopt(String(sid)); } catch (err) { return { ok: false, err: err.message }; } });
    ipcMain.handle('srv-save', async (e, json) => { try { if (typeof json !== 'string' || json.length > 40e6) throw new Error('العالم كبير مرة'); return { ok: true, v: await SRV.saveAdopted(json) }; } catch (err) { return { ok: false, err: err.message }; } });
    ipcMain.handle('srv-release', async () => { try { await SRV.releaseAdopted(); } catch (err) {} return { ok: true }; });
  } else {
    // this copy IS the server: its world from the cloud, hosting with the server's code; saves go back to the cloud
    const id = process.env.PW_SERVER; let boot = null, finalDone = null;
    const setRun = o => { try { const r = readJSON(RUNF) || {}; fs.writeFileSync(RUNF, JSON.stringify(Object.assign(r, { id, pid: process.pid }, o))); } catch (e) {} };
    setRun({ beat: Date.now() });
    // heartbeat for the guardian: only while frames run (a hung game gets restarted)
    setInterval(() => { if (Date.now() - (global.__pwLastFrame || Date.now()) < 20000) setRun({ beat: Date.now() }); }, 5000);
    ipcMain.handle('srv-boot', async () => {
      if (boot) return { ok: true, v: boot };
      try { const r = await SRV.startHosting(id); boot = { id, name: r.s.name, code: r.s.code, mode: r.s.mode, seed: r.s.seed, max: r.s.max, public: r.s.public, world: r.world, bans: r.bans, members: r.s.members.map(m => ({ uid: m.uid, name: m.name, role: m.role })) };
        setRun({ name: r.s.name, up: true }); return { ok: true, v: boot }; }
      catch (err) { setRun({ err: err.message }); setTimeout(() => quit(), 300); return { ok: false, err: err.message }; } });
    ipcMain.on('srv-status', (e, st) => { try { SRV.status(st || {}); } catch (err) {} });
    ipcMain.handle('srv-save', async (e, json, final) => {
      try { if (typeof json !== 'string' || json.length > 40e6) throw new Error('العالم كبير مرة'); const v = await SRV.save(id, json); return { ok: true, v }; }
      catch (err) { return { ok: false, err: err.message }; } finally { if (final && finalDone) finalDone(); } });
    ipcMain.handle('srv-local', () => ({ id, name: boot ? boot.name : '', stopping: false }));
    // asked to stop: the world is saved one last time, the server is let go, then this copy closes
    const stop = () => { if (finalDone) return; finalDone = () => { finalDone = () => {}; Promise.resolve(SRV.release()).catch(() => {}).finally(() => { try { fs.rmSync(RUNF, { force: true }); fs.rmSync(STOPF, { force: true }); } catch (e) {} quit(); }); };
      WC.send('srv-final'); setTimeout(() => finalDone && finalDone(), 20000); };
    setInterval(() => { if (fs.existsSync(STOPF)) stop(); }, 1000);
    closedFs.push(() => { try { fs.rmSync(RUNF, { force: true }); } catch (e) {} });
  }
  for (const ch of ['srv-start', 'srv-stop', 'srv-local', 'srv-boot', 'srv-save', 'srv-running', 'game-running', 'cdn-installed', 'cdn-info']) if (!handlers.has(ch)) handlers.set(ch, () => ch === 'srv-local' || ch === 'srv-running' ? null : { ok: false, err: 'من تطبيق Premium Games' });
  // ---- the page side: the app's preload gives the page TVDESK
  const pre = fs.readFileSync(path.join(__dirname, 'preload.js'), 'utf8');
  const nick = () => { const a = SRV.account() || {}; return a.username || process.env.PREMIUM_GAMES_USER || 'Player'; };
  new Function('require', 'process', 'location', pre)(r => r === 'electron' ? electron : require(r), { platform: 'win32' }, { search: '?nick=' + encodeURIComponent(nick()) + '&ed=' + edition() });
  // cloud saves come before the game reads its storage; trophies while it runs; saves go up when it closes
  return { query: '?nick=' + encodeURIComponent(nick()) + '&ed=' + edition() + (process.env.PREMIUM_CONSOLE === '1' ? '&console=1' : '') + (process.env.PW_SERVER ? '&srv=' + encodeURIComponent(process.env.PW_SERVER) + '&hl=1' : ''),
    // a server copy never touches the player's cloud saves or trophies
    before: () => process.env.PW_SERVER ? null : PSI.beforeGame(), started: () => { if (process.env.PW_SERVER) return; gameIcon.ready = true; PSI.startTick(() => WIN); trophies(); setInterval(trophies, 20000); }, after: () => { if (process.env.PW_SERVER) return; trophies(); return PSI.afterGame(); } };
  // the game's icon the developers published: Premium Games gets it ("icon <png file>" / "icon none") for the desktop shortcut and the library tile
  function gameIcon() { if (!gameIcon.ready) return; let img = ''; try { img = G.localStorage.getItem('bf-game-icon') || ''; } catch (e) { return; } if (gameIcon.last === img) return;
    const png = /^data:image\/png;base64,/.test(img) ? Buffer.from(img.split(',')[1], 'base64') : null;
    if (png && N.winIcon) { try { N.winIcon(png); } catch (e) {} }   // this window (title bar, taskbar) at once
    const ev = process.env.PREMIUM_GAMES_EVENTS; if (!ev) { gameIcon.last = img; return; }
    try { let line = 'icon none'; if (png) { const f = require('path').join(DATA, 'game-icon.png'); fs.mkdirSync(DATA, { recursive: true }); fs.writeFileSync(f, png); line = 'icon ' + f; }
      fs.appendFileSync(ev, line + '\n'); gameIcon.last = img; } catch (e) {} }
  if (!process.env.PW_SERVER) setInterval(gameIcon, 3000);
  // trophies earned in the game also go to Premium Games for this edition (its events file: "trophy <id>" lines)
  function trophies() { gameIcon(); const ev = process.env.PREMIUM_GAMES_EVENTS; if (!ev) return; let tro = {}; try { tro = JSON.parse(G.localStorage.getItem('qitaa-settings') || '{}').tro || {}; } catch (e) { return; }
    const sent = trophies.sent || (trophies.sent = new Set()); const lines = Object.keys(tro).filter(k => /^[A-Za-z0-9_-]{1,40}$/.test(k) && !sent.has(k)); if (!lines.length) return;
    try { fs.appendFileSync(ev, lines.map(k => 'trophy ' + k + '\n').join('')); for (const k of lines) sent.add(k); } catch (e) {} }
};
