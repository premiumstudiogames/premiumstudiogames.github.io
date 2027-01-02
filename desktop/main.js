'use strict';
// Premium Games desktop client: hosts the store, installs / launches / removes games.
const { app, BrowserWindow, ipcMain, shell, protocol, net, Menu, Tray, nativeImage } = require('electron');
const path = require('path');
const fs = require('fs');
const fsp = fs.promises;
const crypto = require('crypto');
const zlib = require('zlib');
const { pathToFileURL } = require('url');
const os = require('os');

const SITE = 'https://premiumstudiogames.github.io/';
const SITE_ORIGIN = new URL(SITE).origin;
const VERSION_LABEL = app.getVersion().split('.').map(n => n.padStart(2, '0')).join('.');
const ICON = path.join(__dirname, 'build', 'icon.ico');
let _logo = null; const LOGO_URI = () => _logo || (_logo = (() => { try { return 'data:image/png;base64,' + fs.readFileSync(path.join(__dirname, 'logo.png')).toString('base64'); } catch (e) { return ''; } })());
// Falcon 🦅: the installed app refuses to run with debugging / remote-control switches (its fuses already turn off
// running as plain Node, NODE_OPTIONS and --inspect; this catches Chromium's own remote debugging)
if (app.isPackaged && process.argv.some(x => /^--(remote-debugging-port|remote-debugging-pipe|inspect|inspect-brk|js-flags)/.test(x))) {
  try { require('electron').dialog.showErrorBox('Falcon', 'Premium Games ما يشتغل مع أدوات التصحيح أو التحكم عن بعد.'); } catch (e) {} app.exit(3); }

protocol.registerSchemesAsPrivileged([{
  scheme: 'psgame',
  privileges: { standard: true, secure: true, supportFetchAPI: true, stream: true, corsEnabled: true }
}, {   // the console's media gallery: screenshots and clips shown inside the console
  scheme: 'psmedia',
  privileges: { standard: true, secure: true, supportFetchAPI: true, stream: true }
}]);

/* ---------------- paths + registry ---------------- */
const LOCAL = process.env.LOCALAPPDATA || app.getPath('userData');
/* (0.0.56) Everything in one folder, like Steam:  %USERPROFILE%\Premium Games\
     Games\   installed games              Engine\   Premium Engine versions      Console\   the console mode's own system
     Saves\   each game's saves/settings   Mods\     mods                         Media\Images, Media\Videos   screenshots and clips
   each with its own icon. What was in the old places (AppData, Pictures, Videos) moves here the first time; a folder that can't
   move yet (a game holding its files open) is used where it is and moves on a later start. */
// (0.0.57) like Steam: C:\Program Files\Premium Games. Windows asks once (like Steam's installer) to make the folder and let
// the PC's users write in it, so games install and update without asking again. Said no: the user's own folder, asked again in a week.
// (0.0.61) every folder name in capital letters: PREMIUM GAMES, GAMES, ENGINE, CONSOLE, SAVES, MODS, MEDIA\IMAGES, MEDIA\VIDEOS, APP
const HOME_ROOT = path.join(app.getPath('home'), 'PREMIUM GAMES'), PF_ROOT = path.join(process.env.ProgramFiles || 'C:\\Program Files', 'PREMIUM GAMES');
// a folder whose name differs only in letter case is renamed (Windows needs a step through another name)
function fixCase(p) { try { const dir = path.dirname(p), want = path.basename(p); const have = fs.readdirSync(dir).find(n => n.toLowerCase() === want.toLowerCase());
  if (!have || have === want) return true; const tmp = path.join(dir, want + '.~case'); fs.renameSync(path.join(dir, have), tmp);
  try { fs.renameSync(tmp, p); } catch (e) { try { fs.renameSync(tmp, path.join(dir, have)); } catch (_) {} return false; } return true; } catch (e) { return false; } }
const caseOk = p => { try { return fs.readdirSync(path.dirname(p)).includes(path.basename(p)); } catch (e) { return true; } };
function canWrite(d) { try { fs.mkdirSync(d, { recursive: true }); const t = path.join(d, '.pg-w' + process.pid); fs.writeFileSync(t, ''); fs.rmSync(t, { force: true }); return true; } catch (e) { return false; } }
function pickRoot() {
  if (process.env.PREMIUM_GAMES_ROOT) return process.env.PREMIUM_GAMES_ROOT; if (process.platform !== 'win32') return HOME_ROOT;
  if (canWrite(PF_ROOT)) return PF_ROOT;
  return HOME_ROOT; }
const PG_ROOT = pickRoot();
// (0.0.58) asked from the open window, after a click: a Windows prompt asked from a hidden start only blinks in the taskbar
let pfAsking = false;
let caseAsking = false;
async function askRootCase(win) {
  if (caseAsking || process.platform !== 'win32' || !app.isPackaged || process.env.PREMIUM_GAMES_ROOT || PG_ROOT !== PF_ROOT || !win || win.isDestroyed()) return;
  const have = (() => { try { return fs.readdirSync(path.dirname(PF_ROOT)).find(n => n.toLowerCase() === 'premium games'); } catch (e) { return null; } })();
  const appIn = path.dirname(process.execPath);
  if (!have || (have === 'PREMIUM GAMES' && (!underPF(process.execPath) || path.basename(appIn) === 'APP'))) return;
  // (0.0.63) no question from us: it is done by itself, once. Windows itself still shows its own approval (C:\Program Files is
  // Windows' folder: nothing may rename there without it). Tried once per version: a "no", or a try that failed, is not asked again
  // at every start. Before, the folder was in use while renaming (the keeper and the every-minute task started us again from it),
  // so it failed and was asked again and again.
  const mark = path.join(app.getPath('userData'), 'case-asked.json'), CASELOG = path.join(app.getPath('userData'), 'case.log'); let M = {}; try { M = JSON.parse(fs.readFileSync(mark, 'utf8')) || {}; } catch (e) {}
  if (M.ver === app.getVersion() && (M.n || 0) >= 1) return;
  caseAsking = true;
  try {
    try { fs.writeFileSync(mark, JSON.stringify({ ver: app.getVersion(), n: (M.ver === app.getVersion() ? M.n || 0 : 0) + 1, at: Date.now() })); } catch (e) {}
    while (running.size || busy.size || PREP.size) await new Promise(r => setTimeout(r, 3000));
    const q = v => String(v).replace(/'/g, "''"), pf = path.dirname(PF_ROOT), exeName = path.basename(process.execPath);
    const inner = `$p=${process.pid}; $pf='${q(pf)}'; $have='${q(have)}'; $log='${q(CASELOG)}'
function L($m) { try { Add-Content -Path $log -Value ((Get-Date).ToString('o') + ' ' + $m) } catch {} }
$old = Join-Path $pf $have; $new = Join-Path $pf 'PREMIUM GAMES'
L "start: $old"
schtasks /Change /TN 'Premium Games' /DISABLE 2>&1 | Out-Null
try { Wait-Process -Id $p -Timeout 20 -ErrorAction Stop } catch {}
function Free { Get-CimInstance Win32_Process | Where-Object { ($_.CommandLine -like '*keeper.ps1*') -or ($_.ExecutablePath -and $_.ExecutablePath.StartsWith($old + '\\', [StringComparison]::OrdinalIgnoreCase)) } | ForEach-Object { try { Stop-Process -Id $_.ProcessId -Force -ErrorAction Stop; L ("stopped " + $_.Name) } catch {} } }
function Fix($dir, $name, $want) { $tmp = $want + '.~case'
  for ($i = 0; $i -lt 60; $i++) { Free; try { Rename-Item -LiteralPath (Join-Path $dir $name) -NewName $tmp -ErrorAction Stop; break } catch { if ($i -eq 59) { L "rename $name failed: $_" }; Start-Sleep 1 } }
  if (Test-Path -LiteralPath (Join-Path $dir $tmp)) { Rename-Item -LiteralPath (Join-Path $dir $tmp) -NewName $want; L "renamed $name -> $want" } }
if ($have -cne 'PREMIUM GAMES') { Fix $pf $have 'PREMIUM GAMES' }
$a = Get-ChildItem -LiteralPath $new -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -ieq 'APP' -and $_.Name -cne 'APP' }
if ($a) { Fix $new $a.Name 'APP' }
schtasks /Change /TN 'Premium Games' /ENABLE 2>&1 | Out-Null
$exe = Join-Path $new ('APP\\' + '${q(exeName)}'); if (-not (Test-Path -LiteralPath $exe)) { $exe = '${q(process.execPath)}' }
L "done"; Start-Process explorer.exe -ArgumentList ('"' + $exe + '"')`;
    const enc = Buffer.from(inner, 'utf16le').toString('base64');
    const ok = await new Promise(res => require('child_process').execFile('powershell.exe', ['-NoProfile', '-NonInteractive', '-Command', `Start-Process powershell.exe -Verb RunAs -WindowStyle Hidden -ArgumentList '-NoProfile','-NonInteractive','-EncodedCommand','${enc}'`], { windowsHide: true, timeout: 300000 }, e => res(!e)));
    if (!ok) return;   // Windows said no: not asked again until the next version
    markUpdating(); quitting = true; setTimeout(() => app.exit(0), 300);
  } catch (e) {} finally { caseAsking = false; } }
async function askProgramFiles(win) {
  if (pfAsking || process.platform !== 'win32' || !app.isPackaged || process.env.PREMIUM_GAMES_ROOT || PG_ROOT !== HOME_ROOT || !win || win.isDestroyed()) return;
  const mark = path.join(app.getPath('userData'), 'pf-asked.json'); let asked = null; try { asked = JSON.parse(fs.readFileSync(mark, 'utf8')); } catch (e) {}
  if (asked && asked.v === 59 && Date.now() - asked.at < 10 * 60000) return;
  pfAsking = true;
  try { const { dialog } = require('electron');
    const r = await dialog.showMessageBox(win, { type: 'info', title: 'Premium Games', icon: ICON, message: 'نقل ملفات Premium Games إلى C:\\Program Files', detail: 'مثل ستيم: الألعاب والمحرك والحفظ والمودات والصور كلها تكون في\n' + PF_ROOT + '\nويندوز يطلب موافقتك مرة وحدة بس (إجباري).', buttons: ['متابعة'], defaultId: 0, noLink: true });
    try { fs.mkdirSync(path.dirname(mark), { recursive: true }); fs.writeFileSync(mark, JSON.stringify({ v: 59, at: Date.now() })); } catch (e) {}
    const inner = `$d='${PF_ROOT.replace(/'/g, "''")}'; New-Item -ItemType Directory -Force -Path $d | Out-Null; icacls $d /grant '*S-1-5-32-545:(OI)(CI)M' /T /C | Out-Null`;
    const enc = Buffer.from(inner, 'utf16le').toString('base64');
    await new Promise(res => require('child_process').execFile('powershell.exe', ['-NoProfile', '-NonInteractive', '-Command', `Start-Process powershell.exe -Verb RunAs -Wait -WindowStyle Hidden -ArgumentList '-NoProfile','-NonInteractive','-EncodedCommand','${enc}'`], { windowsHide: true, timeout: 300000 }, () => res()));
    if (!canWrite(PF_ROOT)) { await dialog.showMessageBox(win, { type: 'warning', title: 'Premium Games', icon: ICON, message: 'ما تم النقل', detail: 'ويندوز ما أعطى الموافقة. بنسألك مرة ثانية.', buttons: ['حسناً'] }); return; }
    // the files move on the next start (nothing may hold them): wait for any game to close, then start again
    if (running.size) await dialog.showMessageBox(win, { type: 'info', title: 'Premium Games', icon: ICON, message: 'أقفل اللعبة الشغالة', detail: 'الملفات تنتقل أول ما تقفل اللعبة.', buttons: ['حسناً'] });
    const go = () => { if (running.size) return setTimeout(go, 3000); quitting = true; app.relaunch({ args: process.argv.slice(1).filter(a => !/^--(hidden|keeper)$/.test(a)).concat('--show') }); app.exit(0); };
    go();
  } catch (e) {} finally { pfAsking = false; } }
let PG_MOVED = false;   // the games moved this start: their desktop icons are made again (their pictures were in the old place)
function pgMove(oldP, newP) {
  try { if (!fs.existsSync(oldP)) return newP; fs.mkdirSync(path.dirname(newP), { recursive: true });
    if (!fs.existsSync(newP)) { fs.renameSync(oldP, newP); PG_MOVED = true; return newP; }
    let left = 0; for (const f of fs.readdirSync(oldP)) { const a = path.join(oldP, f), b = path.join(newP, f); try { if (!fs.existsSync(b)) fs.renameSync(a, b); else left++; } catch (e) { left++; } }
    if (!left) try { fs.rmSync(oldP, { recursive: true, force: true }); } catch (e) {}
    return newP; } catch (e) { return fs.existsSync(newP) ? newP : oldP; } }
const PGD = (() => { const R = PG_ROOT, P = n => path.join(R, n);
  if (process.platform !== 'win32') return { games: path.join(LOCAL, 'PremiumStudio', 'games'), engine: path.join(LOCAL, 'PremiumStudio', 'engine'), console: path.join(LOCAL, 'PremiumStudio', 'console'), saves: path.join(app.getPath('appData'), 'PremiumGames'), mods: P('MODS'), images: path.join(app.getPath('pictures'), 'Premium Games'), videos: path.join(app.getPath('videos'), 'Premium Games') };
  // a folder comes from where it was last: the user's own «Premium Games» (0.0.56), then the oldest places
  const H = (...a) => R === HOME_ROOT ? null : path.join(HOME_ROOT, ...a);
  const place = (target, ...olds) => { let cur = target; for (const o of olds) if (o) { const r = pgMove(o, target); if (r !== target) cur = r; } return cur; };
  if (R === HOME_ROOT) fixCase(R);
  for (const n of ['GAMES', 'ENGINE', 'CONSOLE', 'SAVES', 'MODS', 'MEDIA']) fixCase(P(n)); for (const n of ['IMAGES', 'VIDEOS']) fixCase(path.join(R, 'MEDIA', n));
  const out = { games: place(P('GAMES'), H('Games'), path.join(LOCAL, 'PremiumStudio', 'games')), engine: place(P('ENGINE'), H('Engine'), path.join(LOCAL, 'PremiumStudio', 'engine')),
    console: place(P('CONSOLE'), H('Console'), path.join(LOCAL, 'PremiumStudio', 'console')), saves: place(P('SAVES'), H('Saves'), path.join(app.getPath('appData'), 'PremiumGames')), mods: place(P('MODS'), H('Mods')),
    images: place(path.join(R, 'MEDIA', 'IMAGES'), H('Media', 'Images'), path.join(app.getPath('pictures'), 'Premium Games')), videos: place(path.join(R, 'MEDIA', 'VIDEOS'), H('Media', 'Videos'), path.join(app.getPath('videos'), 'Premium Games')) };
  // the old folder is gone once nothing of the player's is left in it (only its picture files)
  if (R !== HOME_ROOT) try { const left = d => { try { return fs.readdirSync(d).filter(f => !/^(desktop\.ini|\.folder\.ico)$/i.test(f)).some(f => { const p = path.join(d, f); return !fs.statSync(p).isDirectory() || left(p); }); } catch (e) { return false; } };
    if (fs.existsSync(HOME_ROOT) && !left(HOME_ROOT)) { try { require('child_process').execFileSync('attrib', ['-r', '-s', '-h', '/s', '/d', path.join(HOME_ROOT, '*')], { windowsHide: true, stdio: 'ignore' }); } catch (e) {} fs.rmSync(HOME_ROOT, { recursive: true, force: true }); } } catch (e) {}
  return out; })();
// every folder with its own picture (desktop.ini + a hidden icon inside it, so it keeps it wherever it's looked at from)
function pgIcons() { if (process.platform !== 'win32') return;
  try { fixCase(PG_ROOT); } catch (e) {}   // works where Windows lets us (it needs no prompt); otherwise the folder shows its capital name (desktop.ini)
  const list = [[PG_ROOT, 'Premium Games'], [path.join(PG_ROOT, 'APP'), 'Premium Games'], [PGD.games, 'Games'], [PGD.engine, 'Engine'], [PGD.console, 'Console'], [PGD.saves, 'Saves'], [PGD.mods, 'Mods'], [path.join(PG_ROOT, 'MEDIA'), 'Media'], [PGD.images, 'Images'], [PGD.videos, 'Videos']];
  const cp = require('child_process');
  for (const [dir, name] of list) { try {
    if (!dir.startsWith(PG_ROOT)) continue; fs.mkdirSync(dir, { recursive: true });
    const src = path.join(__dirname, 'build', 'folders', name + '.ico'), ico = path.join(dir, '.folder.ico'), ini = path.join(dir, 'desktop.ini');
    if (dir === path.join(PG_ROOT, 'APP') && !fs.existsSync(dir)) continue;
    const want = `[.ShellClassInfo]\r\nIconResource=.folder.ico,0\r\nIconFile=.folder.ico\r\nIconIndex=0\r\nLocalizedResourceName=${path.basename(dir).toUpperCase()}\r\n`;
    let same = false; try { same = fs.readFileSync(ini, 'utf8') === want && fs.statSync(ico).size === fs.statSync(src).size; } catch (e) {}
    if (same) continue;
    for (const f of [ico, ini]) try { cp.execFileSync('attrib', ['-h', '-s', '-r', f], { windowsHide: true, stdio: 'ignore' }); } catch (e) {}
    fs.copyFileSync(src, ico); fs.writeFileSync(ini, want);
    cp.execFile('attrib', ['+h', '+s', ico], { windowsHide: true }, () => {}); cp.execFile('attrib', ['+h', '+s', ini], { windowsHide: true }, () => {});
    cp.execFile('attrib', ['+r', dir], { windowsHide: true }, () => {}); } catch (e) {} } }
for (const d of Object.values(PGD)) try { fs.mkdirSync(d, { recursive: true }); } catch (e) {}   // every folder is there from the start
const SAVES_OF = dn => path.join(PGD.saves, dn);   // a game's own saves and settings
const GAMES_DIR = PGD.games;
const REG_FILE = path.join(GAMES_DIR, 'installed.json');
const validId = id => typeof id === 'string' && /^[a-z0-9-]{1,40}$/.test(id);
// Console mode is its own system, like a PS5: what is installed from it lives in its own folder and list, shows only in
// console mode, runs only from it (no desktop or Start-menu icons, nothing in the PC library or the tray) and is removed
// only from it. Inside the app a console install's key ends in "--console"; the store page always sees plain keys,
// for the system that is open (fromPage / plainKey).
const CON_DIR = path.join(PGD.console, 'games');
const CON_REG = path.join(CON_DIR, 'installed.json');
const CON = '--console';
const isCon = k => typeof k === 'string' && k.endsWith(CON);
const plainKey = k => isCon(k) ? k.slice(0, -CON.length) : k;
const EDITIONS = ['demo', 'std', 'gold', 'dev'];

// Where each kind of game lives on disk.
// bf-launcher: BLOCKFALL's own Windows launcher, in the folder it expects (it updates itself and the game from its CDN).
// BLOCKFALL is one game: Demo, Standard and Gold share one install and the player picks the edition inside its launcher.
// The Developer edition is its own program (its own folder, data and icon), only for players who own it.
const BFV = {
  blockfall: { dir: 'TERRAVOLT', exe: 'BLOCKFALL3001.exe', data: '.terravolt', name: 'BLOCK I' },
  'blockfall-dev': { dir: 'BLOCKFALL3001-Dev', exe: 'BLOCKFALL3001-Dev.exe', data: '.terravolt-dev', name: 'BLOCK I المطور' }
};
function bfv(game) { const v = BFV[game] || BFV.blockfall, dir = path.join(LOCAL, 'Programs', v.dir);
  return { dir, exe: path.join(dir, v.exe), image: v.exe, data: path.join(app.getPath('appData'), v.data), name: v.name }; }
// install keys from older versions ("blockfall--gold", "blockfall--dev") → the one install key
function bfKey(k) { if (isCon(k)) return k; const [g, e] = String(k || '').split('--'); if (!BFV[g]) return k; return g === 'blockfall' && e === 'dev' ? 'blockfall-dev' : g; }
const BF_DIR = bfv('blockfall').dir, BF_EXE = bfv('blockfall').exe, BF_DATA = bfv('blockfall').data;
function gameDir(id, m) { if (isCon(id)) return path.join(CON_DIR, plainKey(id)); return m && m.type === 'bf-launcher' ? bfv(m.game || bfKey(id)).dir : path.join(GAMES_DIR, id); }
// Every owned edition installs as its own game. Install key = "<game>--<edition>" (older installs keep the plain game id).
const ED_LABEL = { demo: 'Demo', std: 'Standard', gold: 'Gold', dev: 'المبرمج' };
const edTitle = (name, ed) => name + (ED_LABEL[ed] ? ' ' + ED_LABEL[ed] : '');
function keyInfo(key) {
  const r = readReg()[key];
  if (r) return { game: r.game || key.split('--')[0], edition: r.edition };
  const [game, edition] = plainKey(key).split('--');
  return { game, edition: EDITIONS.includes(edition) ? edition : 'demo' };
}

// one list for the app: the PC's installs, and the console's with "--console" keys (each system keeps its own file)
const readJSON = f => { try { const o = JSON.parse(fs.readFileSync(f, 'utf8')); return o && typeof o === 'object' ? o : {}; } catch (e) { return {}; } };
function readReg() { const reg = readJSON(REG_FILE); for (const [k, v] of Object.entries(readJSON(CON_REG))) reg[k + CON] = v; return reg; }
function splitReg(reg) { const pc = {}, con = {}; for (const [k, v] of Object.entries(reg)) (isCon(k) ? con : pc)[plainKey(k)] = v; return { pc, con }; }
async function writeReg(reg) { const { pc, con } = splitReg(reg);
  await fsp.mkdir(GAMES_DIR, { recursive: true }); await fsp.writeFile(REG_FILE, JSON.stringify(pc, null, 2));
  if (Object.keys(con).length || fs.existsSync(CON_REG)) { await fsp.mkdir(CON_DIR, { recursive: true }); await fsp.writeFile(CON_REG, JSON.stringify(con, null, 2)); } }
function writeRegSync(reg) { const { pc, con } = splitReg(reg);
  fs.mkdirSync(GAMES_DIR, { recursive: true }); fs.writeFileSync(REG_FILE, JSON.stringify(pc, null, 2));
  if (Object.keys(con).length || fs.existsSync(CON_REG)) { fs.mkdirSync(CON_DIR, { recursive: true }); fs.writeFileSync(CON_REG, JSON.stringify(con, null, 2)); } }
function installedNow() {
  const reg = readReg(), out = {};
  for (const [id, v] of Object.entries(reg)) {
    const ok = v.type === 'bf-launcher' ? fs.existsSync(bfv(v.game || id).exe) : fs.existsSync(path.join(gameDir(id, v), v.entry || 'index.html'));
    if (ok) out[id] = { ...v, game: v.game || id.split('--')[0] };
  }
  return out;
}
// what one system has installed, with the keys its page uses
function installedFor(con) { const out = {}; for (const [k, v] of Object.entries(installedNow())) if (isCon(k) === !!con) out[plainKey(k)] = v; return out; }
// a key from the store page → the install key in the system that is open (the console's own, or the PC's)
const fromPage = id => { if (typeof id !== 'string') return id; const k = bfKey(plainKey(id)); return consoleOn ? k + CON : k; };

/* ---------------- the signed-in Premium Games account (games play under it) ---------------- */
const USER_FILE = path.join(app.getPath('userData'), 'ps-user.json');
let currentUser = (() => { try { return JSON.parse(fs.readFileSync(USER_FILE, 'utf8')); } catch (e) { return null; } })();
async function setUser(u) {
  const clip = (v, n) => String(v || '').slice(0, n);
  const before = currentUser && currentUser.uid;
  const next = u && typeof u === 'object' ? { username: clip(u.username, 20), name: clip(u.name, 32), pid: clip(u.pid, 10), email: clip(u.email, 120), uid: clip(u.uid, 128), refreshToken: clip(u.refreshToken, 4096) } : null;
  // switched or signed out (like Steam): games running under the old account close first, saving to the old account
  if (before && before !== (next && next.uid)) await closeRunningGames();
  if (next && currentUser && currentUser.uid === next.uid && currentUser.owned) next.owned = currentUser.owned;   // keep what they own until the store sends it again
  currentUser = next;
  try { if (currentUser) fs.writeFileSync(USER_FILE, JSON.stringify(currentUser)); else fs.rmSync(USER_FILE, { force: true }); } catch (e) {}
  writeBfAccount();
  updateTray();
}
function closeRunningGames() {
  if (process.platform === 'win32') for (const g of Object.keys(BFV)) { try { require('child_process').execSync(`taskkill /IM ${bfv(g).image} /F`, { stdio: 'ignore' }); } catch (e) {} }
  for (const k of [...running.keys()]) if (!gameWins.has(k)) markStopped(k);
  return Promise.all([...gameWins.keys()].map(closeWebGame));
}
const playerName = () => (currentUser && (currentUser.username || currentUser.name)) || '';
// BLOCKFALL's launcher: the Premium Games account it should play under
// owned.blockfall = the editions this launcher may open (Demo/Standard/Gold for BLOCKFALL, Developer for its own launcher)
function writeBfAccount() {
  const reg = readReg();
  for (const g of Object.keys(BFV)) {
    try {
      const V = bfv(g), f = path.join(V.data, 'premium_account.json');
      if (!currentUser || !currentUser.username) { fs.rmSync(f, { force: true }); continue; }
      const o = currentUser.owned || {}, main = (o.blockfall || []).filter(e => e !== 'dev');
      const eds = g === 'blockfall' ? main : (((o['blockfall-dev'] || []).length || (o.blockfall || []).includes('dev')) ? ['dev'] : []);
      if (!fs.existsSync(V.data)) { if (!reg[g]) continue; fs.mkdirSync(V.data, { recursive: true }); }
      fs.writeFileSync(f, JSON.stringify({ ...currentUser, owned: { ...o, blockfall: eds }, source: 'premium-studio', at: Date.now() }, null, 1));
    } catch (e) {}
  }
}

// BLOCK I on Premium Engine reads the same account file in its own data folder (editions of BLOCKFALL, cloud saves, servers)
const PGE_ACCOUNT = { 'blockfall-pge': 'blockfall-3001' };
function writePgeAccount(game) {
  const dirName = PGE_ACCOUNT[game]; if (!dirName) return;
  try { const dir = SAVES_OF(dirName), f = path.join(dir, 'premium_account.json');
    if (!currentUser || !currentUser.username) { fs.rmSync(f, { force: true }); return; }
    const o = currentUser.owned || {}; const eds = [...new Set([...(o.blockfall || []), ...(o['blockfall-pge'] || [])])].filter(e => e !== 'dev');
    // developers (the Developer edition) get the game's developer mode
    const dev = ((o['blockfall-dev'] || []).length || (o.blockfall || []).includes('dev')) ? ['dev'] : [];
    fs.mkdirSync(dir, { recursive: true }); fs.writeFileSync(f, JSON.stringify({ ...currentUser, owned: { ...o, blockfall: eds, 'blockfall-dev': dev }, source: 'premium-studio', at: Date.now() }, null, 1));
  } catch (e) {} }

/* ---------------- windows ---------------- */
let mainWin = null;
let bootDone = false;
function bootScreen(onShown) { const shown = () => { if (onShown) { const f = onShown; onShown = null; f(Date.now()); } };
  try { const { screen } = require('electron'), wa = screen.getPrimaryDisplay().workAreaSize;
    const w = new BrowserWindow({ width: Math.min(1100, wa.width), height: Math.min(620, wa.height), center: true, frame: false, resizable: false, show: false, backgroundColor: '#000000', title: 'Premium Games', icon: ICON, skipTaskbar: false, alwaysOnTop: true,
      webPreferences: { contextIsolation: true, sandbox: true, nodeIntegration: false, autoplayPolicy: 'no-user-gesture-required' } });
    w.loadFile(path.join(__dirname, 'boot.html')); w.once('ready-to-show', () => { if (!w.isDestroyed()) { try { w.setAlwaysOnTop(true, 'screen-saver'); } catch (e) {} w.show(); w.moveTop(); } shown(); }); setTimeout(shown, 4000); return w; } catch (e) { shown(); return null; } }
const gameWins = new Map();

function isTrusted(frameUrl) {
  if (!frameUrl) return false;
  if (frameUrl.startsWith('file://') && frameUrl.includes('offline.html')) return true;
  try { return new URL(frameUrl).origin === SITE_ORIGIN; } catch (e) { return false; }
}

// the store page is always asked for fresh (never an old copy kept from before an update); after the app updates, the old copies
// of the store's files are dropped too (pictures and logos keep their names) — sign-ins and settings stay
const FRESH = { extraHeaders: 'pragma: no-cache\ncache-control: no-cache\n' };
app.whenReady().then(async () => { try { const f = path.join(app.getPath('userData'), 'cache-version.txt'); let v = ''; try { v = fs.readFileSync(f, 'utf8'); } catch (e) {}
  if (v !== app.getVersion()) { await require('electron').session.defaultSession.clearCache(); fs.writeFileSync(f, app.getVersion()); } } catch (e) {} });
function createMain(hash, query) {
  const q = query ? '?' + query : '';
  if (GM.asleep) { GM.asleep = false; msgWatchStop(); if (!hash && GM.url) { try { const u = new URL(GM.url); if (u.hash) hash = u.hash.slice(1); } catch (e) {} } }
  if (mainWin && !mainWin.isDestroyed()) {
    if (hash) mainWin.loadURL(SITE + q + '#' + hash, FRESH);
    if (mainWin.isMinimized()) mainWin.restore();
    mainWin.show(); mainWin.focus(); return mainWin;
  }
  // remember the window like Steam does (size, place, maximized); first time it opens big
  const WF = path.join(app.getPath('userData'), 'window.json');
  let ws = null; try { ws = JSON.parse(fs.readFileSync(WF, 'utf8')); } catch (e) {}
  const { screen } = require('electron'), wa = screen.getPrimaryDisplay().workAreaSize;
  mainWin = new BrowserWindow({
    width: ws && ws.w || Math.min(1600, wa.width), height: ws && ws.h || Math.min(980, wa.height), x: ws ? ws.x : undefined, y: ws ? ws.y : undefined, minWidth: 900, minHeight: 600,
    backgroundColor: '#07090c', title: 'Premium Games', icon: ICON, autoHideMenuBar: true, show: false,
    // the window's own buttons sit over the app's top bar (the bar is the window's title bar: drag it to move the window)
    titleBarStyle: 'hidden', titleBarOverlay: { color: '#0a0d11', symbolColor: '#c9d1d9', height: 68 },
    webPreferences: { preload: path.join(__dirname, 'preload.js'), contextIsolation: true, sandbox: true, nodeIntegration: false }
  });
  // the boot screen (black: Premium Games in the middle; Falcon, Premium Engine and Flowers Holding Group under it) shows
  // first, the first time the store opens after the app starts; it fades out once the store is ready (at least ~3.5 s)
  // first the whole screen fades to black (smoothly); once it is fully black the intro comes up on top of it and plays; the black
  // stays under everything until the store is up and running (its page says so), then fades away and the store is there
  const booting = !bootDone; bootDone = true; let bootW = null;
  const bootShown = !booting ? null : new Promise(res => { let started = false; const start = () => { if (started) return; started = true; bootW = bootScreen(res); };
    blackIn('boot', 40000, { inMs: 1300, onFull: start }); setTimeout(start, 3000); });
  const bootBlackOff = () => { if (!booting) return; const t1 = Date.now(), poll = setInterval(async () => {
      if (!mainWin || mainWin.isDestroyed() || Date.now() - t1 > 20000) { clearInterval(poll); blackDone('boot', 0, 1000); return; }
      let ok = false; try { ok = await mainWin.webContents.executeJavaScript("document.readyState === 'complete' && (location.protocol === 'file:' || (document.body.classList.contains('pg-shell') && !document.documentElement.classList.contains('pg-pre')))"); } catch (e) {}
      if (ok) { clearInterval(poll); blackDone('boot', 1800, 1000); } }, 300); }; let readyMain = false;
  const showMain = () => { if (!mainWin || mainWin.isDestroyed()) return; if (!ws ? wa.width <= 1920 : ws.max) mainWin.maximize(); mainWin.show(); setTimeout(async () => { await askProgramFiles(mainWin); }, 1500); };
  mainWin.once('ready-to-show', async () => { readyMain = true; if (!booting) { showMain(); return; } const t0 = await bootShown;
    setTimeout(() => { try { if (bootW && !bootW.isDestroyed()) bootW.webContents.executeJavaScript("document.body.classList.add('out')"); } catch (e) {} setTimeout(() => { showMain(); bootBlackOff(); setTimeout(() => { try { if (bootW && !bootW.isDestroyed()) bootW.close(); } catch (e) {} }, 350); }, 1000); }, Math.max(0, 4300 - (Date.now() - t0))); });
  if (booting) setTimeout(() => { if (!readyMain) { try { if (bootW && !bootW.isDestroyed()) bootW.close(); } catch (e) {} showMain(); blackDone('boot', 0, 1000); } }, 20000);
  const saveWin = () => { try { if (!mainWin || mainWin.isDestroyed() || mainWin.isMinimized()) return; const b = mainWin.getNormalBounds();
    fs.writeFileSync(WF, JSON.stringify({ x: b.x, y: b.y, w: b.width, h: b.height, max: mainWin.isMaximized() })); } catch (e) {} };
  mainWin.on('resize', saveWin); mainWin.on('move', saveWin); mainWin.on('maximize', saveWin); mainWin.on('unmaximize', saveWin);
  mainWin.webContents.setWindowOpenHandler(({ url }) => { openExternal(url); return { action: 'deny' }; });
  mainWin.webContents.on('will-navigate', (e, url) => {
    if (url.startsWith('premiumstudio://')) { e.preventDefault(); handleDeepLink(url); return; }
    if (!isTrusted(url) && !url.startsWith('https://premium-studio-f9bc9.firebaseapp.com')) { e.preventDefault(); openExternal(url); }
  });
  mainWin.webContents.on('did-fail-load', (e, code, desc, url, isMain) => {
    if (isMain && code !== -3) mainWin.loadFile(path.join(__dirname, 'offline.html'));
  });
  mainWin.loadURL(SITE + q + (hash ? '#' + hash : ''), FRESH);
  mainWin.on('close', e => { if (!quitting && tray) { e.preventDefault(); mainWin.hide(); } });
  mainWin.on('closed', () => { mainWin = null; consoleOn = false; syncPadWatch(); });
  mainWin.webContents.on('did-navigate', () => { consoleOn = false; syncPadWatch(); });   // a new page: the console screen says again when it opens
  mainWin.webContents.on('did-finish-load', () => { if (!mainWin) return; mainWin.webContents.send('ps:running', runningList());
    // pages without the app's top bar (the engine's page, the console) still get a strip at the top to drag the window by
    mainWin.webContents.insertCSS("body:not(.pg-shell)::after{content:'';position:fixed;top:0;left:0;right:150px;height:22px;-webkit-app-region:drag;z-index:2147483646}").catch(() => {}); });
  return mainWin;
}
/* ---------------- the app used to be called "Premium Studio": carry everything over to "Premium Games" ----------------
   Same install, account and games; only the name changes. The old desktop / Start-menu icons are renamed (never two icons),
   and the screenshot, clip and game-shortcut folders keep their files. */
function renameLegacy() {
  if (process.platform !== 'win32') return;
  const H = app.getPath('home'), AD = app.getPath('appData');
  const desk = [app.getPath('desktop'), path.join(process.env.PUBLIC || 'C:\\Users\\Public', 'Desktop')];
  const menu = path.join(AD, 'Microsoft', 'Windows', 'Start Menu', 'Programs');
  const pairs = desk.map(d => [path.join(d, 'Premium Studio.lnk'), path.join(d, 'Premium Games.lnk')]).concat([[path.join(menu, 'Premium Studio.lnk'), path.join(menu, 'Premium Games.lnk')]]);
  for (const [o, n] of pairs) { try { if (!fs.existsSync(o)) continue;
      if (fs.existsSync(n)) fs.rmSync(o, { force: true });
      else { const d = shell.readShortcutLink(o); shell.writeShortcutLink(n, 'create', Object.assign({}, d, { description: 'Premium Games' })); fs.rmSync(o, { force: true }); } } catch (e) {} }
  for (const [o, n] of [[path.join(app.getPath('pictures'), 'Premium Studio'), PGD.images],
                        [path.join(app.getPath('videos'), 'Premium Studio'), PGD.videos],
                        [path.join(menu, 'Premium Studio'), path.join(menu, 'Premium Games')]]) {
    try { if (!fs.existsSync(o)) continue; if (!fs.existsSync(n)) { fs.renameSync(o, n); continue; }
      for (const f of fs.readdirSync(o)) { const a = path.join(o, f), b = path.join(n, f); if (!fs.existsSync(b)) fs.renameSync(a, b); }
      fs.rmSync(o, { recursive: true, force: true }); } catch (e) {} }
  void H;
}
/* ---------------- running games (like Steam: the app knows what you're playing) ---------------- */
const running = new Map();   // install key -> {since, game, name}
const FB_KEY = 'AIzaSyBLZ4t7g5S03MFQS8ZF5jKDjKER-Te_Me0';
// a game's name: its engine is said in its details, not in its name (a Premium Engine copy is told apart with "PE")
const pubName = n => String(n || '').replace(/\s*[·\-–]\s*Premium Engine(\s*\d+)?\s*$/i, ' PE').trim();
const FB_DB = 'projects/premium-studio-f9bc9/databases/(default)/documents';
let idTok = { t: '', exp: 0, uid: '' };
async function fbToken() {
  if (!currentUser || !currentUser.refreshToken || !currentUser.uid) return null;
  if (idTok.t && idTok.uid === currentUser.uid && Date.now() < idTok.exp - 60000) return idTok.t;
  const r = await net.fetch(`https://securetoken.googleapis.com/v1/token?key=${FB_KEY}`, { method: 'POST', headers: { 'content-type': 'application/x-www-form-urlencoded' }, body: 'grant_type=refresh_token&refresh_token=' + encodeURIComponent(currentUser.refreshToken) });
  if (!r.ok) return null;
  const j = await r.json();
  idTok = { t: j.id_token, exp: Date.now() + (+j.expires_in || 3600) * 1000, uid: currentUser.uid };
  return idTok.t;
}
async function fbCommit(writes) {
  try { const t = await fbToken(); if (!t) return;
    await net.fetch(`https://firestore.googleapis.com/v1/${FB_DB}:commit`, { method: 'POST', headers: { authorization: 'Bearer ' + t, 'content-type': 'application/json' }, body: JSON.stringify({ writes }) });
  } catch (e) {}
}
// what you're playing, for your friends' list (refreshed every few minutes while a game runs)
function pushPresence() {
  if (!currentUser || !currentUser.uid) return;
  const last = [...running.values()].pop();
  return fbCommit([{ update: { name: `${FB_DB}/presence/${currentUser.uid}`, fields: { game: { stringValue: last ? String(last.name).slice(0, 60) : '' }, gid: { stringValue: last ? String(last.game) : '' } } },
    updateMask: { fieldPaths: ['game', 'gid'] }, updateTransforms: [{ fieldPath: 'at', setToServerValue: 'REQUEST_TIME' }] }]);
}
setInterval(() => { if (running.size) pushPresence(); }, 4 * 60000);
// play time per game, kept on the account
function addPlaytime(r, ms) {
  const min = Math.min(1440, Math.round(ms / 60000));
  if (!currentUser || !currentUser.uid || !r.game) return;
  return fbCommit([{ update: { name: `${FB_DB}/users/${currentUser.uid}/play/${r.game}`, fields: { game: { stringValue: r.game } } }, updateMask: { fieldPaths: ['game'] },
    updateTransforms: [{ fieldPath: 'minutes', increment: { integerValue: String(min) } }, { fieldPath: 'last', setToServerValue: 'REQUEST_TIME' }] }]);
}
const runningList = () => Object.fromEntries([...running].filter(([k]) => isCon(k) === consoleOn).map(([k, v]) => [plainKey(k), { since: v.since, game: v.game, name: v.name, app: !!v.app, closing: stopping.has(k) || !!v.closing }]));
function runningChanged() {
  syncPadWatch();
  if (mainWin && !mainWin.isDestroyed()) mainWin.webContents.send('ps:running', runningList()); watchPushSoon();
  updateTray();
}
/* ---------------- Game mode: Premium Games stays light while you play ----------------
   Steam keeps its store page (steamwebhelper) running behind the game: CPU for its animations and memory that keeps
   growing. Here, once a game is in front:
   - the store page — the heavy part — is closed outright after a short while (not while a voice call or Remote Play runs
     in it, and not while you're looking at it); only Premium Games' small core stays (tray, Shift+Tab, updates, downloads)
   - while it can't close (a call), the page is told to rest: animations and videos stop
   - Premium Games works at a lower priority than the game; the game gets a higher one
   - friends' messages and group messages still reach you: the core checks them (Windows notification + a note over the game)
   - when the game closes, the store comes back where it was if it was open; it also opens at once from the tray
   The same sleep happens when the window sits closed in the tray for a while (nothing behind your back), and the page is
   recycled if its memory grows past a limit while hidden — the app can grow without getting heavier for the player. */
const GM = { asleep: false, url: '', wasVisible: false, idleSince: 0, lastCheck: 0, pri: false };
async function storeBusy() { if (!mainWin || mainWin.isDestroyed()) return false;
  try { return !!(await Promise.race([mainWin.webContents.executeJavaScript('!!(window.__psKeepAwake && window.__psKeepAwake())', true), new Promise(r => setTimeout(() => r(true), 3000))])); } catch (e) { return true; } }
function sleepStore(why) {
  if (!mainWin || mainWin.isDestroyed()) return;
  try { GM.url = mainWin.webContents.getURL(); } catch (e) {} GM.wasVisible = mainWin.isVisible() && !mainWin.isMinimized(); GM.asleep = true;
  try { fs.appendFileSync(path.join(app.getPath('userData'), 'gamemode.log'), new Date().toISOString() + ' store page sleeps: ' + why + '\n'); } catch (e) {}
  try { mainWin.destroy(); } catch (e) {} mainWin = null; updateTray(); msgWatchStart();
}
function wakeStore(show) {
  if (!GM.asleep) return; GM.asleep = false; msgWatchStop();
  if (!show) return; let hash = ''; try { const u = new URL(GM.url); if (u.origin + u.pathname === new URL(SITE).origin + new URL(SITE).pathname) hash = u.hash.slice(1); } catch (e) {}
  createMain(hash || undefined);
}
function gamePriority(on) {
  try { const P = os.constants.priority, mine = (app.getAppMetrics() || []).map(m => m.pid);
    for (const pid of mine) { try { os.setPriority(pid, on ? P.PRIORITY_BELOW_NORMAL : P.PRIORITY_NORMAL); } catch (e) {} }
    for (const [k, c] of pgeProcs) { const pid = c && (c.pid || (c.proc && c.proc.pid)); if (pid) { try { os.setPriority(pid, on ? P.PRIORITY_ABOVE_NORMAL : P.PRIORITY_NORMAL); } catch (e) {} } }
  } catch (e) {} GM.pri = on; }
async function gameModeTick() {
  const playing = [...running.values()].some(r => !r.app) && !consoleOn;
  if (playing !== GM.pri) gamePriority(playing);
  if (mainWin && !mainWin.isDestroyed()) {
    const looking = mainWin.isVisible() && mainWin.isFocused() && !mainWin.isMinimized();
    if (looking) { GM.idleSince = 0; mainWin.webContents.send('ps:gamemode', false); return; }
    if (!GM.idleSince) GM.idleSince = Date.now();
    const hiddenTray = !mainWin.isVisible();
    const after = playing ? 20000 : hiddenTray ? 10 * 60000 : 0;
    if (playing) mainWin.webContents.send('ps:gamemode', true);
    if (!after || consoleOn || Date.now() - GM.idleSince < after) return;
    if (process.env.PREMIUM_GAMES_ROOT && !GM.test) return;   // the tests drive the page: it sleeps only in the game mode test
    if (await storeBusy()) return;   // a call / Remote Play lives in the page: it stays (resting)
    sleepStore(playing ? 'a game is in front' : 'hidden in the tray');
  }
  // the page grew too big while hidden: recycled (fresh memory) — at most once in 30 min
  try { if (mainWin && !mainWin.isDestroyed() && !mainWin.isVisible() && Date.now() - (GM.recycled || 0) > 30 * 60000) {
    const pid = mainWin.webContents.getOSProcessId(), mt = (app.getAppMetrics() || []).find(m => m.pid === pid);
    if (mt && mt.memory && mt.memory.workingSetSize > 700 * 1024 && !(await storeBusy())) { GM.recycled = Date.now(); sleepStore('its memory grew'); } } } catch (e) {}
}
setInterval(() => { gameModeTick().catch(() => {}); }, 5000);
global.__psTest = Object.assign(global.__psTest || {}, { GM, markRunning: k => markRunning(k), markStopped: k => markStopped(k), mainWin: () => mainWin, gameModeTick });
// friends' messages while the page sleeps: checked here (REST), every 40 s
let msgT = null; const msgSeen = {};
async function fbGetJSON(url, body) { const t = await fbToken(); if (!t) return null; const r = await net.fetch(url, { method: body ? 'POST' : 'GET', headers: { authorization: 'Bearer ' + t, 'content-type': 'application/json' }, body: body ? JSON.stringify(body) : undefined }); return r.ok ? r.json() : null; }
const fv = v => !v ? undefined : 'stringValue' in v ? v.stringValue : 'timestampValue' in v ? Date.parse(v.timestampValue) : 'integerValue' in v ? +v.integerValue : 'mapValue' in v ? Object.fromEntries(Object.entries(v.mapValue.fields || {}).map(([k, x]) => [k, fv(x)])) : 'arrayValue' in v ? (v.arrayValue.values || []).map(fv) : undefined;
async function lastMsg(parent) { const r = await fbGetJSON(`https://firestore.googleapis.com/v1/${FB_DB}/${parent}:runQuery`, { structuredQuery: { from: [{ collectionId: 'msgs' }], orderBy: [{ field: { fieldPath: 'at' }, direction: 'DESCENDING' }], limit: 1 } });
  const d = r && r[0] && r[0].document; if (!d) return null; const f = Object.fromEntries(Object.entries(d.fields || {}).map(([k, x]) => [k, fv(x)])); f.id = d.name.split('/').pop(); return f; }
async function msgCheck(first) {
  if (!currentUser || !currentUser.uid) return; const me = currentUser.uid;
  const fr = await fbGetJSON(`https://firestore.googleapis.com/v1/${FB_DB}/users/${me}/friends?pageSize=200`); const convs = [];
  for (const d of (fr && fr.documents) || []) { const f = Object.fromEntries(Object.entries(d.fields || {}).map(([k, x]) => [k, fv(x)])); if (f.status === 'ok') { const id = d.name.split('/').pop(); convs.push({ key: 'd:' + id, parent: 'chats/' + [me, id].sort().join('_'), title: '@' + (f.username || '') }); } }
  const gr = await fbGetJSON(`https://firestore.googleapis.com/v1/${FB_DB}:runQuery`, { structuredQuery: { from: [{ collectionId: 'groups' }], where: { fieldFilter: { field: { fieldPath: 'members' }, op: 'ARRAY_CONTAINS', value: { stringValue: me } } }, limit: 50 } });
  for (const x of gr || []) if (x.document) convs.push({ key: 'g:' + x.document.name.split('/').pop(), parent: 'groups/' + x.document.name.split('/').pop(), title: fv((x.document.fields || {}).name) || 'مجموعة' });
  for (const c of convs.slice(0, 60)) { const m = await lastMsg(c.parent).catch(() => null); if (!m) continue; const prev = msgSeen[c.key]; msgSeen[c.key] = m.id;
    if (first || !prev || prev === m.id || m.from === me) continue;
    const who = c.key.startsWith('g:') ? (m.name ? '@' + m.name + ' · ' : '') + c.title : c.title, text = m.kind === 'invite' ? '🎮 يدعوك تلعب' : String(m.text || '').slice(0, 120);
    msgNote(who, text); }
}
// A friend calls: a call window like Discord's pops up over everything (over a game too, even with the store closed in the
// tray): the friend, a ringtone, Answer and Decline. With the store open the page tells us (it sees the call at once); with it
// asleep or closed the core checks for calls every few seconds itself. Answer opens the store and joins the call there.
let callWin = null, callCur = null, callPend = null, callT = null; const callGone = new Set();
const callHTML = (name, kind) => `<!doctype html><html dir="rtl"><head><meta charset="utf-8"><style>
*{box-sizing:border-box;margin:0}html,body{height:100%;background:transparent;overflow:hidden;font-family:'Segoe UI',Tahoma,sans-serif;user-select:none}
.c{position:absolute;inset:8px;border-radius:14px;background:linear-gradient(#141a21,#0b0f13);border:1.5px solid #3fd46a;box-shadow:0 10px 40px rgba(0,0,0,.6),0 0 0 4px rgba(63,212,106,.12);display:flex;align-items:center;gap:16px;padding:16px 18px;color:#e9edf1;animation:in .35s ease-out}
@keyframes in{from{transform:translateY(20px);opacity:0}}
.av{position:relative;width:74px;height:74px;flex:none;border-radius:50%;background:hsl(${[...String(name)].reduce((h, c) => (h * 31 + c.charCodeAt(0)) % 360, 0)},45%,38%);display:grid;place-items:center;font-size:32px;font-weight:700}
.av::before,.av::after{content:'';position:absolute;inset:-6px;border-radius:50%;border:2px solid #3fd46a;animation:p 1.6s ease-out infinite}.av::after{animation-delay:.8s}
@keyframes p{from{transform:scale(.9);opacity:.9}to{transform:scale(1.35);opacity:0}}
.t{flex:1;min-width:0}.t small{display:block;color:#3fd46a;font-size:12px;font-weight:700;letter-spacing:.08em}.t b{display:block;font-size:21px;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;margin:2px 0}.t span{color:#9aa5af;font-size:13px}
.b{display:flex;gap:10px}a{width:54px;height:54px;border-radius:50%;display:grid;place-items:center;text-decoration:none;font-size:24px;color:#fff;transition:transform .15s}a:hover{transform:scale(1.08)}
.ok{background:#2fb456;animation:sh 1.2s ease-in-out infinite}.no{background:#e0443a}@keyframes sh{0%,100%{transform:rotate(0)}10%,30%{transform:rotate(-12deg)}20%,40%{transform:rotate(12deg)}50%{transform:rotate(0)}}
svg{width:26px;height:26px;fill:#fff}</style></head><body><div class="c"><div class="av">${String(name || '?').replace(/^[@\s]+/, '').charAt(0).toUpperCase().replace(/[<&>]/g, '')}</div>
<div class="t"><small>${kind === 'party' ? 'INCOMING PARTY CALL' : kind === 'remote' ? 'REMOTE PLAY INVITE' : 'INCOMING VOICE CALL'}</small><b>${String(name || '').replace(/[<&>"]/g, '')}</b><span>${kind === 'remote' ? 'يدعوك للعب معه' : 'يتصل عليك…'}</span></div>
<div class="b"><a class="no" href="#decline" title="رفض"><svg viewBox="0 0 24 24"><path d="M12 9c-1.6 0-3.2.25-4.7.73v3.1c0 .4-.23.74-.56.9-.98.49-1.87 1.12-2.66 1.85-.18.18-.43.28-.7.28-.28 0-.53-.11-.71-.29L.29 13.08a.996.996 0 0 1 0-1.41C3.34 8.78 7.46 7 12 7s8.66 1.78 11.71 4.67c.18.18.29.43.29.71 0 .28-.11.53-.29.71l-2.48 2.48c-.18.18-.43.29-.71.29-.27 0-.52-.11-.7-.28a11.27 11.27 0 0 0-2.67-1.85.996.996 0 0 1-.56-.9v-3.1C15.15 9.25 13.6 9 12 9z"/></svg></a>
<a class="ok" href="#accept" title="رد"><svg viewBox="0 0 24 24"><path d="M6.6 10.8c1.4 2.8 3.8 5.1 6.6 6.6l2.2-2.2c.3-.3.7-.4 1-.2 1.1.4 2.3.6 3.6.6.6 0 1 .4 1 1V20c0 .6-.4 1-1 1-9.4 0-17-7.6-17-17 0-.6.4-1 1-1h3.5c.6 0 1 .4 1 1 0 1.3.2 2.5.6 3.6.1.3 0 .7-.2 1L6.6 10.8z"/></svg></a></div></div>
<script>/* the ringtone: two soft tones, again and again */
const A=new AudioContext();function ring(){const t=A.currentTime;[[659,0],[523,.18],[659,.5],[523,.68]].forEach(([f,d])=>{const o=A.createOscillator(),g=A.createGain();o.type='sine';o.frequency.value=f;g.gain.setValueAtTime(0,t+d);g.gain.linearRampToValueAtTime(.22,t+d+.02);g.gain.exponentialRampToValueAtTime(.001,t+d+.17);o.connect(g).connect(A.destination);o.start(t+d);o.stop(t+d+.2);});}
ring();setInterval(ring,2200);</script></body></html>`;
function showCall(c) {
  if (!c || !c.id || callGone.has(c.id)) return;
  if (callCur && callCur.id === c.id && callWin && !callWin.isDestroyed()) return;
  closeCall(); callCur = c;
  try { if (mainWin && !mainWin.isDestroyed()) mainWin.flashFrame(true); } catch (e) {}
  // the page shows its own call card when the store is in front: the window is for everywhere else
  if (mainWin && !mainWin.isDestroyed() && mainWin.isVisible() && !mainWin.isMinimized() && mainWin.isFocused() && !running.size) return;
  const { screen } = require('electron'), wa = screen.getPrimaryDisplay().workArea, W = 430, H = 128;
  const w = callWin = new BrowserWindow({ width: W, height: H, x: wa.x + wa.width - W - 16, y: wa.y + wa.height - H - 16, frame: false, transparent: true, resizable: false, alwaysOnTop: true, skipTaskbar: false,
    show: false, focusable: true, hasShadow: false, title: 'مكالمة من ' + (c.name || ''), icon: ICON, backgroundColor: '#00000000', webPreferences: { sandbox: true, contextIsolation: true, autoplayPolicy: 'no-user-gesture-required' } });
  w.setAlwaysOnTop(true, 'screen-saver'); w.setVisibleOnAllWorkspaces(true);
  w.loadURL('data:text/html;charset=utf-8,' + encodeURIComponent(callHTML(c.name, c.kind)));
  w.once('ready-to-show', () => { if (!w.isDestroyed()) { w.showInactive(); w.flashFrame(true); } });
  w.webContents.on('did-navigate-in-page', (e, url) => { const h = url.split('#')[1]; if (h === 'accept' || h === 'decline') callAction(c, h); });
  w.on('closed', () => { if (callWin === w) callWin = null; });
  setTimeout(() => { if (callCur && callCur.id === c.id) { callGone.add(c.id); closeCall(); } }, 60000);   // it stops ringing after a minute, like a phone
}
function closeCall() { const w = callWin; callWin = null; callCur = null; try { if (w && !w.isDestroyed()) w.destroy(); } catch (e) {} try { if (mainWin && !mainWin.isDestroyed()) mainWin.flashFrame(false); } catch (e) {} }
function callAction(c, act) {
  callGone.add(c.id); closeCall();
  const page = mainWin && !mainWin.isDestroyed();
  if (act === 'decline') { if (page) mainWin.webContents.send('ps:call-action', { id: c.id, act }); else fbCommit([{ update: { name: `${FB_DB}/calls/${c.id}`, fields: { status: { stringValue: 'ended' } } }, updateMask: { fieldPaths: ['status'] } }]); return; }
  callPend = { id: c.id, at: Date.now() };
  if (page) { if (mainWin.isMinimized()) mainWin.restore(); mainWin.show(); mainWin.focus(); mainWin.webContents.send('ps:call-action', { id: c.id, act }); callPend = null; }
  else { wakeStore(false); GM.asleep = false; createMain('friends'); }
}
async function callCheck() {
  if (!currentUser || !currentUser.uid || (mainWin && !mainWin.isDestroyed())) return; const me = currentUser.uid;
  const r = await fbGetJSON(`https://firestore.googleapis.com/v1/${FB_DB}:runQuery`, { structuredQuery: { from: [{ collectionId: 'calls' }], where: { fieldFilter: { field: { fieldPath: 'members' }, op: 'ARRAY_CONTAINS', value: { stringValue: me } } } } });
  let ring = null;
  for (const x of r || []) { const d = x.document; if (!d) continue; const f = Object.fromEntries(Object.entries(d.fields || {}).map(([k, v]) => [k, fv(v)])); const id = d.name.split('/').pop();
    const fl = d.fields || {}, inn = ((fl.in || {}).arrayValue || {}).values || [], at = typeof f.at === 'number' ? f.at : Date.parse(d.updateTime || '') || 0;
    if (f.status === 'ended' || f.kind === 'group' || f.host === me || inn.some(v => v.stringValue === me) || Date.now() - at > 90000) continue;
    const names = ((fl.names || {}).mapValue || {}).fields || {}; ring = { id, kind: f.kind || 'voice', name: fv(names[f.host]) || 'صديق' }; }
  if (ring) showCall(ring); else if (callCur) closeCall();
}
// calls while the store sleeps come from the watcher's live listener; asking Firestore (REST) is only the fallback when the
// watcher can't run (no internet when it started): every 30 s, not every 5 (polling was most of the store's daily reads)
function callWatch() { if (callT) return; callT = setInterval(() => { if (!watchOk) callCheck().catch(() => {}); }, 30000); }
// the page asks for the black screen (the console turning on / off): it answers once the screen is fully black
ipcMain.handle('ps:blackIn', guard(async key => { if (!/^[\w-]{1,20}$/.test(key || '')) return false; return new Promise(res => { blackIn('ui:' + key, 8000, { inMs: 450, onFull: () => res(true) }); setTimeout(() => res(false), 3000); }); }));   // waits until the screen is fully black (the page changes under it)
ipcMain.handle('ps:blackOut', guard(async key => { if (/^[\w-]{1,20}$/.test(key || '')) blackDone('ui:' + key, 0, 800); return true; }));
ipcMain.handle('ps:titleBar', guard(async o => { const ok = x => typeof x === 'string' && /^#[0-9a-f]{6}$/i.test(x); if (o && ok(o.c) && ok(o.s) && mainWin && !mainWin.isDestroyed()) { try { mainWin.setTitleBarOverlay({ color: o.c, symbolColor: o.s, height: 68 }); } catch (e) {} } return true; }));
ipcMain.handle('ps:callRing', guard(async c => { if (c && typeof c.id === 'string' && /^[\w-]{1,64}$/.test(c.id)) showCall({ id: c.id, name: String(c.name || '').slice(0, 40), kind: String(c.kind || 'voice').slice(0, 10) }); return true; }));
ipcMain.handle('ps:callStop', guard(async id => { if (callCur && (!id || callCur.id === id)) closeCall(); return true; }));
ipcMain.handle('ps:callPending', guard(async () => { const p = callPend; callPend = null; return p && Date.now() - p.at < 120000 ? p : null; }));
/* The watcher: while the store page sleeps, a small hidden page (SITE/watch.html) keeps real-time listeners on your calls and
   your friends' / groups' last messages. A listener costs a read when it starts and one per change, so a sleeping store
   costs nothing; the old way asked Firestore every 5 s (calls) and 40 s (messages) all day. REST is only the fallback. */
let watchWin = null, watchOk = false, watchMsgs = false, watchUid = '';
/* The phone (Premium Games mobile, premiumstudiogames.github.io/m/): this PC shows there under its own name, with what it has
   installed and what it is downloading, and the phone can tell it to install or start a game you own. The watcher keeps that
   link (Realtime Database devices/<uid>/<this PC>, no Firestore reads) all the time the app runs; the message and call
   listeners above only while the store sleeps. */
const DEV_FILE = path.join(app.getPath('userData'), 'device-id.txt');
const DEV_ID = (() => { try { const v = fs.readFileSync(DEV_FILE, 'utf8').trim(); if (/^[a-z0-9]{12,40}$/.test(v)) return v; } catch (e) {}
  const v = require('crypto').randomBytes(12).toString('hex'); try { fs.mkdirSync(path.dirname(DEV_FILE), { recursive: true }); fs.writeFileSync(DEV_FILE, v); } catch (e) {} return v; })();
const DEV_NAME = (() => { try { return String(require('os').hostname() || 'PC').slice(0, 40); } catch (e) { return 'PC'; } })();
let watchSent = '', watchPushT = null;
function watchState() {
  const games = {}; for (const [k, v] of Object.entries(installedNow())) if (!isCon(k)) games[k] = { g: v.game || k.split('--')[0], e: v.edition || k.split('--')[1] || '', v: String(v.version || '') };
  const prog = {}; for (const [k, p] of progNow) if (!isCon(k) && p && p.phase && p.phase !== 'clear') prog[k] = { p: String(p.phase), r: Math.round(p.received || 0), t: Math.round(p.total || 0) };
  const run = [...running.keys()].filter(k => !isCon(k));
  return { games, prog, run, wol: wolCards() };
}
function watchPush(force) {
  if (!watchWin || watchWin.isDestroyed() || !watchOk) return;
  let st; try { st = JSON.stringify(watchState()); } catch (e) { return; }
  if (!force && st === watchSent) return; watchSent = st;
  watchWin.webContents.executeJavaScript(`window.pgDev && window.pgDev.state(${st})`).catch(() => {});
}
function watchPushSoon() { if (watchPushT) return; watchPushT = setTimeout(() => { watchPushT = null; watchPush(false); }, 1000); }
// this PC's wired / wireless cards (for turning it on from the phone: Wake-on-LAN sent by another PC on the network)
function wolCards() {
  const out = []; try { for (const [name, list] of Object.entries(require('os').networkInterfaces())) for (const a of list || []) {
    if (a.internal || a.family !== 'IPv4' || !a.mac || a.mac === '00:00:00:00:00:00' || /vmware|virtual|vbox|hyper-v|loopback|vethernet|wsl/i.test(name)) continue;
    const ip = a.address.split('.').map(Number), nm = String(a.netmask || '255.255.255.0').split('.').map(Number);
    out.push({ mac: a.mac.toLowerCase(), bc: ip.map((v, i) => (v | (~nm[i] & 255)) & 255).join('.') }); } } catch (e) {}
  return out.slice(0, 4);
}
// the magic packet: 6 × FF then the card's address 16 times, sent to the network's broadcast (ports 9 and 7), a few times
function sendWake(list) {
  const dgram = require('dgram');
  for (const it of String(list || '').split(',').slice(0, 4)) { const [mac, bc0] = it.split('@'); if (!/^([0-9a-f]{2}:){5}[0-9a-f]{2}$/i.test(mac || '')) continue;
    const bc = /^\d{1,3}(\.\d{1,3}){3}$/.test(bc0 || '') ? bc0 : '255.255.255.255', m = Buffer.from(mac.split(':').map(h => parseInt(h, 16)));
    const pkt = Buffer.alloc(102, 0xff); for (let i = 0; i < 16; i++) m.copy(pkt, 6 + i * 6);
    const sock = dgram.createSocket('udp4'); sock.on('error', () => { try { sock.close(); } catch (e) {} });
    sock.bind(() => { try { sock.setBroadcast(true); } catch (e) {} let n = 0;
      const go = () => { for (const port of [9, 7]) { sock.send(pkt, port, bc); if (bc !== '255.255.255.255') sock.send(pkt, port, '255.255.255.255'); } if (++n < 3) setTimeout(go, 300); else setTimeout(() => { try { sock.close(); } catch (e) {} }, 500); };
      go(); }); }
}
// the PC's power from the phone (sleep / restart / shut down): only a fresh command (a minute old at most), never one left from before
function powerCmd(what) {
  if (process.platform !== 'win32') return; const { spawn } = require('child_process');
  if (what === 'sleep') { msgNote('Premium Games', 'الجهاز بينام بطلب من جوالك');
    setTimeout(() => spawn('powershell.exe', ['-NoProfile', '-WindowStyle', 'Hidden', '-Command', 'Add-Type -AssemblyName System.Windows.Forms; [System.Windows.Forms.Application]::SetSuspendState([System.Windows.Forms.PowerState]::Suspend, $false, $false)'], { detached: true, stdio: 'ignore', windowsHide: true }).unref(), 1500); }
  else if (what === 'shutdown' || what === 'restart') { msgNote('Premium Games', (what === 'shutdown' ? 'الجهاز بيطفي' : 'الجهاز بيعيد التشغيل') + ' بعد 15 ثانية بطلب من جوالك');
    spawn('shutdown.exe', [what === 'shutdown' ? '/s' : '/r', '/t', '15', '/c', 'Premium Games: requested from your phone'], { detached: true, stdio: 'ignore', windowsHide: true }).unref(); }
}
// a command from the phone: only the signed-in account's own (the database lets nobody else write there), only games it owns
async function remoteCmd(c) {
  if (!c || typeof c !== 'object' || !currentUser || !currentUser.uid || currentUser.uid !== watchUid) return;
  const game = String(c.game || ''), ed = String(c.edition || '');
  try {
    if (c.t === 'install') {
      if (!validId(game) || (ed && !EDITIONS.includes(ed))) return;
      const man = await fetchManifest(), m = (man.games || {})[game]; if (!m) return;
      const own = await ownsGame(game); if (!own.ok) { msgNote('Premium Games', 'ما قدرنا نحمّل اللعبة من جوالك: الحساب ما يملكها'); return; }
      const key = ['bf-launcher', 'pge'].includes(m.type) ? game : game + '--' + (ed || 'std');
      msgNote('Premium Games', 'بدأ تحميل ' + (m.name || game) + ' من جوالك');
      await install(key, {}); send('ps:installed-changed', {}); watchPush(true);
      msgNote('Premium Games', 'خلص تحميل ' + (m.name || game) + ' ✓');
    } else if (c.t === 'launch') {
      const k = String(c.key || ''); if (!installedNow()[k] || isCon(k)) return;
      await launchWithUpdate(k, EDITIONS.includes(ed) ? ed : undefined, {}); watchPushSoon();
    } else if (c.t === 'stop') {
      const k = String(c.key || ''); if (!running.has(k) || isCon(k)) return; await stopGame(k); watchPushSoon();
    } else if (c.t === 'power') {
      if (!(typeof c.at === 'number' && Math.abs(Date.now() - c.at) < 60000)) return;
      if (['sleep', 'restart', 'shutdown'].includes(c.key)) powerCmd(c.key);
    } else if (c.t === 'wake') {
      if (!(typeof c.at === 'number' && Math.abs(Date.now() - c.at) < 60000)) return; sendWake(c.key);
    }
  } catch (e) { msgNote('Premium Games', userMsg(e)); watchPush(true); }
}
function msgNote(who, text) {
  flash('💬 ' + who + ': ' + text);
  try { const { Notification } = require('electron'); if (Notification.isSupported()) { const n = new Notification({ title: who, body: text, icon: ICON, silent: false }); n.on('click', () => { wakeStore(false); createMain('friends'); }); n.show(); } } catch (e) {}
}
function watchStart() {
  if (watchWin && !watchWin.isDestroyed()) return; watchOk = false;
  try {
    const w = watchWin = new BrowserWindow({ show: false, width: 200, height: 100, skipTaskbar: true, focusable: false,
      webPreferences: { preload: path.join(__dirname, 'watch-preload.js'), contextIsolation: true, sandbox: true, nodeIntegration: false, backgroundThrottling: false } });
    w.webContents.setAudioMuted(true);
    w.webContents.on('will-navigate', e => e.preventDefault()); w.webContents.setWindowOpenHandler(() => ({ action: 'deny' }));
    w.on('closed', () => { if (watchWin === w) { watchWin = null; watchOk = false; } });
    w.webContents.on('render-process-gone', () => { try { w.destroy(); } catch (e) {} });
    w.loadURL(SITE + 'watch.html?v=' + Date.now() + '&dev=' + DEV_ID + '&name=' + encodeURIComponent(DEV_NAME) + '&app=' + encodeURIComponent(app.getVersion()) + '&msgs=' + (watchMsgs ? 1 : 0)).catch(() => {});
  } catch (e) { watchWin = null; }
}
function watchStop() { const w = watchWin; watchWin = null; watchOk = false; try { if (w && !w.isDestroyed()) w.destroy(); } catch (e) {} }
ipcMain.on('ps:watch', (e, type, data) => {
  if (!watchWin || watchWin.isDestroyed() || e.sender !== watchWin.webContents) return;
  if (type === 'ready') { watchOk = true; watchUid = typeof data === 'string' ? data : ''; watchSent = ''; watchPush(true); }
  else if (type === 'user') { watchUid = typeof data === 'string' ? data : ''; if (!data) watchOk = false; }
  else if (type === 'remote') remoteCmd(data);
  else if (type === 'call') { if (mainWin && !mainWin.isDestroyed()) return; if (data && typeof data.id === 'string' && /^[\w-]{1,64}$/.test(data.id)) showCall({ id: data.id, name: String(data.name || '').slice(0, 40), kind: String(data.kind || 'voice').slice(0, 10) }); else if (callCur) closeCall(); }
  else if (type === 'msg' && data && typeof data.title === 'string') msgNote(String(data.title).slice(0, 80), String(data.text || '').slice(0, 120));
});
function watchMsgsSet(on) { watchMsgs = on; if (watchWin && !watchWin.isDestroyed()) watchWin.webContents.executeJavaScript(`window.pgWatch && window.pgWatch.msgs(${on ? 'true' : 'false'})`).catch(() => {}); }
function msgWatchStart() {
  watchStart(); watchMsgsSet(true); if (msgT) return; msgCheck(true).catch(() => {});
  msgT = setInterval(() => { if (!watchOk) { if (!watchWin || watchWin.isDestroyed()) watchStart(); msgCheck(false).catch(() => {}); } }, 5 * 60000);   // fallback only
}
function msgWatchStop() { clearInterval(msgT); msgT = null; watchMsgsSet(false); }   // the watcher stays: the phone's link
app.whenReady().then(() => { watchStart(); setInterval(() => { if (!watchWin || watchWin.isDestroyed()) watchStart(); else watchPush(false); }, 60000); });
// app: a console app (YouTube, Premium Engine) - it runs in the console like a game (Home, Control Center, switcher)
function markRunning(key, app) {
  if (running.has(key)) return;
  const g = app || readReg()[key] || {};
  running.set(key, { since: Date.now(), game: g.game || key.split('--')[0], name: g.name || key, console: isCon(key), app: !!app });
  frontKey = key;
  pushPresence(); runningChanged();
  if (g.type === 'bf-launcher') { watchBf(); gameKeys(true); }
}
function markStopped(key) {
  const r = running.get(key); if (!r) return;
  if (r.console && !r.app) { const mins = Math.round((Date.now() - r.since) / 60000); csLog('game-stop', { game: r.game, key, minutes: mins }); csGame(r.game, x => ({ minutes: x.minutes + mins })); }
  // play time (the library shows it): the minutes it ran, added to the game's entry
  if (!r.app) { const ms = Math.max(0, Date.now() - r.since); if (ms > 15000) { try { const reg = readReg(); if (reg[key]) { reg[key].playMs = (reg[key].playMs || 0) + ms; writeReg(reg).catch(() => {}); } } catch (e) {} } }
  running.delete(key); setTimeout(autoUpdateGames, 3000);   // its update (if one came out while it ran)
  setTimeout(() => pmsAfterStop(key).catch(() => {}), 2500);
  if (GM.asleep && GM.wasVisible && ![...running.values()].some(x => !x.app)) setTimeout(() => { if (GM.asleep) wakeStore(true); }, 1500);   // back to the store, where it was
  if (!r.app) addPlaytime(r, Date.now() - r.since); pushPresence(); runningChanged();
  if (frontKey === key) frontKey = '';
  if (ccKey === key && ccWin && !ccWin.isDestroyed()) closeCC();
  if (ovKey === key) closeOverlay();
  if (recKey === key && recWin && !recWin.isDestroyed()) recWin.webContents.send('rec:stop');
  if (![...running.keys()].some(k => ['bf-launcher', 'pge'].includes((readReg()[k] || {}).type))) gameKeys(false);
}
// BLOCKFALL runs as its own program: watch its process
let bfTimer = null;
function bfAlive(game) {
  const V = bfv(game || 'blockfall');
  // newer launchers say whether a window is open (it may stay in the tray after you close it)
  try { const st = JSON.parse(fs.readFileSync(path.join(V.data, 'premium_state.json'), 'utf8'));
    if (Date.now() - st.at < 15000) return Promise.resolve(!!st.open);
    if (Date.now() - st.at < 600000) return Promise.resolve(false);   // it was reporting and stopped: closed
  } catch (e) {}
  return new Promise(res => {
    if (process.platform !== 'win32') return res(false);
    require('child_process').execFile('tasklist', ['/FI', 'IMAGENAME eq ' + V.image, '/NH'], { windowsHide: true }, (e, out) => res(!e && String(out || '').toLowerCase().includes(V.image.toLowerCase())));
  });
}
function watchBf() {
  if (bfTimer) return;
  const misses = {};
  bfTimer = setInterval(async () => {
    const bfKeys = [...running.keys()].filter(k => (readReg()[k] || {}).type === 'bf-launcher');
    if (!bfKeys.length) { clearInterval(bfTimer); bfTimer = null; return; }
    for (const k of bfKeys) {
      if (stopping.has(k)) continue; const game = (readReg()[k] || {}).game || k, alive = await bfAlive(game);
      if (alive) { misses[k] = 0; continue; }
      if (Date.now() - running.get(k).since < 45000) continue;   // still starting (or updating itself)
      if ((misses[k] = (misses[k] || 0) + 1) >= 3) { markStopped(k); delete misses[k]; }
    }
  }, 5000);
}
/* ---------------- cloud saves (like Steam Cloud) ----------------
   A web game's saved data (its localStorage) goes to the player's account when the game closes,
   and comes back before it starts, on any PC. Kept at users/<uid>/cloud/<game>. */
const cloudRestore = new Map();   // install key -> {clear, data}
async function fbGet(docPath) {
  const t = await fbToken(); if (!t) return undefined;
  const r = await net.fetch(`https://firestore.googleapis.com/v1/${FB_DB}/${docPath}`, { headers: { authorization: 'Bearer ' + t } });
  if (r.status === 404) return null;
  if (!r.ok) return undefined;
  return r.json();
}
async function cloudPull(key) {
  cloudRestore.delete(key);
  const g = readReg()[key]; if (!g || g.type !== 'manifest' || !currentUser || !currentUser.uid) return;
  const game = g.game || key.split('--')[0], uid = currentUser.uid;
  let d; try { d = await fbGet(`users/${uid}/cloud/${game}`); } catch (e) { d = undefined; }
  if (d === undefined) return;   // offline: play with what's on this PC
  const at = d && d.fields && d.fields.at ? Date.parse(d.fields.at.timestampValue) : 0;
  const otherUser = g.cloudUid && g.cloudUid !== uid;
  if (d && (otherUser || !g.cloudAt || at > g.cloudAt)) {
    let data = {}; try { data = JSON.parse(d.fields.data.stringValue || '{}'); } catch (e) {}
    cloudRestore.set(key, { clear: true, data });
  } else if (!d && otherUser) cloudRestore.set(key, { clear: true, data: {} });   // another account played here before: start clean
  const reg = readReg(); if (reg[key]) { reg[key].cloudUid = uid; if (d) reg[key].cloudAt = at; await writeReg(reg); }
}
async function cloudPush(key, json) {
  const g = readReg()[key]; if (!g || !currentUser || !currentUser.uid || typeof json !== 'string' || json.length > 900000) return;
  const game = g.game || key.split('--')[0];
  await fbCommit([{ update: { name: `${FB_DB}/users/${currentUser.uid}/cloud/${game}`, fields: { data: { stringValue: json }, size: { integerValue: String(json.length) } } },
    updateTransforms: [{ fieldPath: 'at', setToServerValue: 'REQUEST_TIME' }] }]);
  const reg = readReg(); if (reg[key]) { reg[key].cloudUid = currentUser.uid; reg[key].cloudAt = Date.now() + 5000; await writeReg(reg); }
}
const lastSave = new Map();   // install key -> localStorage JSON from the game page (latest)
async function snapshot(key) {
  const w = gameWins.get(key); if (!w || w.isDestroyed()) return;
  try { const json = await Promise.race([w.webContents.executeJavaScript('JSON.stringify(Object.assign({}, localStorage))'), new Promise(r => setTimeout(() => r(null), 2000))]);
    if (typeof json === 'string') lastSave.set(key, json); } catch (e) {}
}
setInterval(() => { for (const k of gameWins.keys()) snapshot(k); }, 60000);
// close a web game: take its saves first, then close; resolves after it's closed and the saves went up
function closeWebGame(key) {
  const w = gameWins.get(key); if (!w || w.isDestroyed()) return Promise.resolve();
  return snapshot(key).then(() => new Promise(res => { const t = setTimeout(res, 6000); w.once('closed', () => { clearTimeout(t); res(); }); w.close(); }))
    .then(() => pushing.get(key)).catch(() => {});
}
const pushing = new Map();
ipcMain.on('game:save', (e, json) => {
  const k = [...gameWins].find(([, w]) => !w.isDestroyed() && w.webContents === e.sender);
  if (k && typeof json === 'string') lastSave.set(k[0], json);
  e.returnValue = true;
});
ipcMain.on('game:cloud', e => {
  const k = [...gameWins].find(([, w]) => !w.isDestroyed() && w.webContents === e.sender);
  const r = k && cloudRestore.get(k[0]); if (k) cloudRestore.delete(k[0]);
  e.returnValue = r || null;
});

const stopping = new Set();
async function stopGame(key) {
  if (key === TV_KEY) { closeTv(); return; }
  const g = readReg()[key];
  if (g && g.type === 'bf-launcher') {
    if (stopping.has(key)) return; stopping.add(key); runningChanged();
    // ask the launcher to save and close; if it doesn't, close it
    const V = bfv(g.game || key);
    try { fs.writeFileSync(path.join(V.data, 'premium_cmd.json'), JSON.stringify({ cmd: 'close', at: Date.now() })); } catch (e) {}
    const t0 = Date.now();
    while (Date.now() - t0 < 25000) { await new Promise(r => setTimeout(r, 1000)); if (!(await bfAlive(g.game || key))) break; }
    if (process.platform === 'win32') { try { require('child_process').execSync(`taskkill /IM ${V.image} /F`, { stdio: 'ignore' }); } catch (e) {} }
    try { fs.rmSync(path.join(V.data, 'premium_cmd.json'), { force: true }); } catch (e) {}
    stopping.delete(key); markStopped(key); return;
  }
  const c = pgeProcs.get(key);
  if (c && c.exitCode === null) {   // asked to close (the game saves as it quits); after 15 s it's closed
    if (stopping.has(key)) return; stopping.add(key); runningChanged();
    const done = new Promise(r => c.once('exit', r));
    if (process.platform === 'win32') require('child_process').execFile('taskkill', ['/PID', String(c.pid)], { windowsHide: true }, () => {}); else c.kill('SIGTERM');
    if (await Promise.race([done.then(() => true), new Promise(r => setTimeout(() => r(false), 6000))]) === false) { try { c.kill('SIGKILL'); } catch (e) {} if (process.platform === 'win32') await killPid(c.pid, true); await Promise.race([done, new Promise(r => setTimeout(r, 3000))]); }   // 6 s to save, then closed by force
    stopping.delete(key); markStopped(key); return;
  }
  const ad = pgeAdopted.get(key);
  if (ad && process.platform === 'win32') { if (stopping.has(key)) return; stopping.add(key); runningChanged();
    const wins = (await exeProcs(ad.image, ad.dir)).filter(p => p.win); for (const p of wins) await killPid(p.pid, false);
    for (let i = 0; i < 6 && await exeRunning(ad.image, ad.dir); i++) await new Promise(r => setTimeout(r, 1000));
    for (const p of await exeProcs(ad.image, ad.dir)) if (p.win || wins.some(w => w.pid === p.pid)) await killPid(p.pid, true);   // still there: closed by force
    clearInterval(ad.t); pgeAdopted.delete(key); stopping.delete(key); markStopped(key); return; }
  const w = gameWins.get(key);
  if (w && !w.isDestroyed()) { const r = running.get(key); if (r) r.closing = true; runningChanged(); await closeWebGame(key); } else markStopped(key);
}

async function quitApp() {
  if (running.size) {
    const { dialog } = require('electron');
    const r = await dialog.showMessageBox({ type: 'question', title: 'Premium Games', icon: ICON, message: 'فيه لعبة شغالة', detail: [...running.values()].map(x => x.name).join('، ') + '\nتنقفل اللعبة (بعد ما تحفظ) ويطلع Premium Games.', buttons: ['أقفلها واطلع', 'إلغاء'], defaultId: 0, cancelId: 1 });
    await Promise.all([...running.keys()].map(k => stopGame(k)));
  }
  quitting = true; app.quit();
}
/* ---------------- tray: the app keeps running in the background, like Steam ---------------- */
let tray = null, quitting = false;
function updateTray() {
  if (!tray) return;
  const games = Object.entries(installedFor(false));
  const items = [
    { label: 'المتجر', click: () => createMain('store') },
    { label: 'المكتبة', click: () => createMain('library') },
    { label: 'الأصدقاء', click: () => createMain('friends') },
    { label: 'الشاشة الكبيرة', click: () => createMain('bigpicture') },
    { type: 'separator' }
  ];
  if (running.size) for (const [k, r] of [...running].filter(([k]) => !isCon(k))) items.push({ label: `■ إغلاق ${r.name}`, click: () => stopGame(k) });
  else for (const [k, v] of games.slice(0, 8)) items.push({ label: v.name, click: () => playFromOutside(k) });
  items.push({ type: 'separator' }, { label: 'خروج من Premium Games', click: () => quitApp() });
  tray.setContextMenu(Menu.buildFromTemplate(items));
  tray.setToolTip(running.size ? 'Premium Games — ' + [...running.values()].map(r => r.name).join('، ') : 'Premium Games');
}
function makeTray() {
  try {
    tray = new Tray(nativeImage.createFromPath(ICON));
    tray.on('click', () => createMain());
    tray.on('double-click', () => createMain());
    updateTray();
  } catch (e) { tray = null; }
}
// started from a desktop shortcut or the tray: play only if signed in, otherwise open the sign-in
function playFromOutside(key) {
  if (isCon(key)) { createMain('bigpicture'); return; }   // the console's games start only from console mode
  if (!currentUser || !currentUser.uid) { createMain(); return; }
  launchWithUpdate(key).catch(e => { if (e && e.owned === false) return; createMain(); });
}

// web links open in the PC's browser - never from console mode (nothing in the console takes the player to the desktop)
function openExternal(url) { if (consoleOn) return; if (/^https?:\/\//.test(url)) shell.openExternal(url); }

// Before starting a game that updates from its own manifest, pull the newest version (like the game's standalone app does).
/* ---------------- screenshots (F12) and the in-game overlay (Shift+Tab), like Steam ---------------- */
const SHOTS = () => PGD.images;
const gameFolder = key => { const g = readReg()[key] || {}; return String(g.base || g.name || key).replace(/[\\/:*?"<>|]/g, '').trim() || 'Game'; };
async function screenshot(key) {
  try {
    let img = null;
    const w = gameWins.get(key);
    if (w && !w.isDestroyed()) img = await w.webContents.capturePage();
    else {   // a game in its own program (BLOCKFALL): the screen it's on
      const { desktopCapturer, screen } = require('electron'), d = screen.getPrimaryDisplay();
      const src = (await desktopCapturer.getSources({ types: ['screen'], thumbnailSize: { width: d.size.width * d.scaleFactor, height: d.size.height * d.scaleFactor } }))[0];
      img = src && src.thumbnail;
    }
    if (!img || img.isEmpty()) return null;
    const dir = path.join(SHOTS(), gameFolder(key)); await fsp.mkdir(dir, { recursive: true });
    const t = new Date(), pad = n => String(n).padStart(2, '0');
    const f = path.join(dir, `${t.getFullYear()}-${pad(t.getMonth() + 1)}-${pad(t.getDate())} ${pad(t.getHours())}.${pad(t.getMinutes())}.${pad(t.getSeconds())}.png`);
    await fsp.writeFile(f, img.toPNG());
    flash('📸 انحفظت اللقطة'); if (consoleOn) csLog('screenshot', { game: (running.get(key) || {}).game || key, file: path.basename(f) });
    return f;
  } catch (e) { return null; }
}
// psmedia://shot/<game>/<file>.png and psmedia://clip/<game>/<file>.webm - only files in those two folders; videos seek (ranges)
const mediaRoot = kind => kind === 'shot' ? SHOTS() : kind === 'clip' ? CLIPS() : null;
const mediaUrl = (kind, file) => 'psmedia://' + kind + '/' + path.relative(mediaRoot(kind), file).split(path.sep).map(encodeURIComponent).join('/');
function serveMedia(req) {
  const u = new URL(req.url), root = mediaRoot(u.hostname), no = s => new Response('', { status: s });
  if (!root) return no(404);
  let rel = ''; try { rel = decodeURIComponent(u.pathname).replace(/^\/+/, ''); } catch (e) { return no(400); }
  const f = path.resolve(root, rel);
  if (!f.startsWith(path.resolve(root) + path.sep) || !(u.hostname === 'shot' ? /\.png$/i : /\.webm$/i).test(f)) return no(404);
  let st; try { st = fs.statSync(f); } catch (e) { return no(404); } if (!st.isFile()) return no(404);
  const type = u.hostname === 'shot' ? 'image/png' : 'video/webm', size = st.size, { Readable } = require('stream');
  const m = /^bytes=(\d*)-(\d*)$/.exec(req.headers.get('range') || '');
  if (m && size) { let a = m[1] ? +m[1] : size - +m[2], b = m[1] && m[2] ? +m[2] : size - 1; if (!m[1]) b = size - 1; a = Math.max(0, a); b = Math.min(size - 1, b);
    if (a > b) return new Response('', { status: 416, headers: { 'Content-Range': `bytes */${size}` } });
    return new Response(Readable.toWeb(fs.createReadStream(f, { start: a, end: b })), { status: 206, headers: { 'Content-Type': type, 'Content-Length': String(b - a + 1), 'Content-Range': `bytes ${a}-${b}/${size}`, 'Accept-Ranges': 'bytes' } }); }
  return new Response(Readable.toWeb(fs.createReadStream(f)), { status: 200, headers: { 'Content-Type': type, 'Content-Length': String(size), 'Accept-Ranges': 'bytes' } });
}
app.whenReady().then(() => protocol.handle('psmedia', serveMedia));
// the clips (F9), newest first: shown and played inside the console
ipcMain.handle('ps:clips', guard(async () => {
  const out = [], root = CLIPS(); let dirs = []; try { dirs = await fsp.readdir(root, { withFileTypes: true }); } catch (e) { return out; }
  for (const d of dirs) { if (!d.isDirectory()) continue; let files = []; try { files = await fsp.readdir(path.join(root, d.name)); } catch (e) { continue; }
    for (const f of files.filter(f => /\.webm$/i.test(f))) { const file = path.join(root, d.name, f); try { const st = await fsp.stat(file); if (st.size) out.push({ url: mediaUrl('clip', file), name: f.replace(/\.webm$/i, ''), folder: d.name, size: st.size, at: st.mtimeMs }); } catch (e) {} } }
  return out.sort((a, b) => b.at - a.at).slice(0, 60);
}));
ipcMain.handle('ps:screenshots', guard(async gid => {
  const out = [];
  for (const [k, v] of Object.entries(installedNow())) { if ((v.game || k.split('--')[0]) !== gid) continue;
    const dir = path.join(SHOTS(), gameFolder(k)); let files = []; try { files = (await fsp.readdir(dir)).filter(f => f.endsWith('.png')); } catch (e) {}
    for (const f of files) out.push(path.join(dir, f)); }
  const uniq = [...new Set(out)].sort().reverse().slice(0, 24);
  const { nativeImage } = require('electron');
  return uniq.map(f => { try { return { file: f, url: mediaUrl('shot', f), name: path.basename(f, '.png'), thumb: nativeImage.createFromPath(f).resize({ width: 360 }).toDataURL() }; } catch (e) { return null; } }).filter(Boolean);
}));
ipcMain.handle('ps:openShots', guard(async file => { if (consoleOn) throw new Error('الصور تنفتح داخل الكونسل'); if (typeof file === 'string' && path.resolve(file).startsWith(SHOTS())) shell.showItemInFolder(file); else { await fsp.mkdir(SHOTS(), { recursive: true }); shell.openPath(SHOTS()); } return true; }));

// game recording (F9 starts, F9 again saves), like Steam's — saved to Videos\Premium Games\<game>
let recWin = null, recKey = '', recT = null, recLive = false, recStopAsked = false;
const CLIPS = () => PGD.videos;
async function toggleRecord(key) {
  // F9 while the recorder is still starting must stop it right after it starts (not start a second one)
  if (recKey) { if (recLive) { if (recWin && !recWin.isDestroyed()) recWin.webContents.send('rec:stop'); } else recStopAsked = true; return; }
  recKey = key; recLive = false; recStopAsked = false;
  try {
    let sourceId = '';
    const w = gameWins.get(key);
    if (w && !w.isDestroyed()) sourceId = w.getMediaSourceId();
    else { const { desktopCapturer } = require('electron'); const src = (await desktopCapturer.getSources({ types: ['screen'] }))[0]; sourceId = src && src.id; }
    if (!sourceId) { recKey = ''; return; }
    if (!recWin || recWin.isDestroyed()) {
      recWin = new BrowserWindow({ show: false, width: 200, height: 100, webPreferences: { preload: path.join(__dirname, 'recorder-preload.js'), contextIsolation: false, sandbox: false, backgroundThrottling: false } });
      await recWin.loadFile(path.join(__dirname, 'recorder.html'));   // a file page is a secure context, so it can record (a data: page can't)
    }
    recWin.webContents.send('rec:start', sourceId);
    clearTimeout(recT); recT = setTimeout(() => { if (recKey && recWin && !recWin.isDestroyed()) recWin.webContents.send('rec:stop'); }, 10 * 60000);   // 10 minutes at most
  } catch (e) { console.log('recording failed:', e && e.message); recKey = ''; }
}
ipcMain.on('rec:started', () => { recLive = true; flash('⏺ يسجّل… اضغط F9 عشان توقف');
  if (recStopAsked) { recStopAsked = false; setTimeout(() => { if (recWin && !recWin.isDestroyed()) recWin.webContents.send('rec:stop'); }, 1500); } });
ipcMain.on('rec:error', (e, m) => { console.log('recording failed:', m); recKey = ''; recLive = false; flash('ما قدرت أسجّل'); });
ipcMain.on('rec:done', async (e, bytes) => {
  const key = recKey; recKey = ''; recLive = false; clearTimeout(recT);
  if (!bytes || !bytes.length) { flash('ما انحفظ المقطع: ما وصلت صورة من اللعبة'); return; }   // never save an empty video
  try { const dir = path.join(CLIPS(), gameFolder(key)); await fsp.mkdir(dir, { recursive: true });
    const t = new Date(), pad = n => String(n).padStart(2, '0');
    await fsp.writeFile(path.join(dir, `${t.getFullYear()}-${pad(t.getMonth() + 1)}-${pad(t.getDate())} ${pad(t.getHours())}.${pad(t.getMinutes())}.${pad(t.getSeconds())}.webm`), Buffer.from(bytes));
    flash('🎬 انحفظ المقطع'); } catch (er) { flash('ما انحفظ المقطع'); }
});
ipcMain.handle('ps:openClips', guard(async () => { if (consoleOn) throw new Error('المقاطع تنفتح داخل الكونسل'); await fsp.mkdir(CLIPS(), { recursive: true }); shell.openPath(CLIPS()); return true; }));

// small notice at the bottom corner, above any game
let flashWin = null, flashT = null;
function flash(text) {
  try {
    const { screen } = require('electron'), wa = screen.getPrimaryDisplay().workArea;
    if (!flashWin || flashWin.isDestroyed()) {
      flashWin = new BrowserWindow({ width: 300, height: 64, x: wa.x + wa.width - 320, y: wa.y + wa.height - 84, frame: false, transparent: true, alwaysOnTop: true, focusable: false, skipTaskbar: true, show: false, resizable: false, webPreferences: { sandbox: true, contextIsolation: true } });
      flashWin.setAlwaysOnTop(true, 'screen-saver'); flashWin.setIgnoreMouseEvents(true);
    }
    flashWin.loadURL('data:text/html;charset=utf-8,' + encodeURIComponent(`<html dir="rtl"><body style="margin:0;font:600 15px 'Segoe UI',Tahoma,sans-serif;color:#fff"><div style="margin:6px;padding:14px 16px;background:rgba(17,21,31,.94);border:1px solid #2c3446;border-inline-start:4px solid #ffcc1f">${text.replace(/</g, '&lt;')}</div></body></html>`));
    flashWin.showInactive(); clearTimeout(flashT); flashT = setTimeout(() => { if (flashWin && !flashWin.isDestroyed()) flashWin.hide(); }, 2600);
  } catch (e) {}
}

// the overlay: a see-through layer over the game with what Steam's has — time played, achievements, screenshot, friends, close the game
let ovWin = null, ovKey = '';
async function achievementsFor(game) {
  try { const t = await fbToken(); if (!t || !currentUser) return [];
    const r = await net.fetch(`https://firestore.googleapis.com/v1/${FB_DB}/users/${currentUser.uid}/achievements?pageSize=300`, { headers: { authorization: 'Bearer ' + t } });
    const j = await r.json(); return (j.documents || []).map(d => d.fields).filter(f => f.game && f.game.stringValue === game).map(f => f.id.stringValue);
  } catch (e) { return []; }
}
function ovHTML(d) {
  const esc = t => String(t).replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));
  const all = Object.entries(d.defs || {}), got = new Set(d.got), O = { platinum: 0, gold: 1, silver: 2, bronze: 3 };
  const CUP = '<svg viewBox="0 0 24 24" width="16" height="16" style="vertical-align:-3px"><path fill="currentColor" d="M7 2h10v2h3.5v3.2A4.3 4.3 0 0 1 16.4 11.5 5.1 5.1 0 0 1 13 14.4V17h3.2v3H7.8v-3H11v-2.6a5.1 5.1 0 0 1-3.4-2.9A4.3 4.3 0 0 1 3.5 7.2V4H7zm0 4H5.5v1.2A2.3 2.3 0 0 0 7 9.4zm10 0v3.4a2.3 2.3 0 0 0 1.5-2.2V6z"/></svg>';
  return `<!doctype html><html dir="rtl"><head><meta charset="utf-8"><style>
  *{box-sizing:border-box;margin:0}body{font-family:"Segoe UI",Tahoma,sans-serif;color:#eef2f8;background:rgba(5,8,14,.78);height:100vh;display:flex;flex-direction:column;user-select:none}
  header{display:flex;align-items:center;gap:22px;padding:22px 36px;background:rgba(10,14,22,.9);border-bottom:1px solid #2c3446}
  .ps{background:#000;border:1px solid #2c3446;padding:3px 9px;font:800 20px sans-serif;direction:ltr}.ps i{font-style:normal}.ps i+i{color:#ffcc1f}
  h1{font-size:22px;flex:1}.t{color:#9aa4b8;font-size:15px}
  main{flex:1;display:grid;grid-template-columns:minmax(0,1fr) minmax(0,1.3fr);gap:24px;padding:30px 36px;min-height:0}
  .card{background:rgba(17,22,34,.95);border:1px solid #2c3446;padding:20px;overflow:auto}
  .card h2{font-size:16px;margin-bottom:14px;color:#c9d2e3}
  a{display:block;text-decoration:none;color:#eef2f8;background:#1d2638;padding:15px 18px;margin-bottom:10px;font-size:16px;border:1px solid #2c3446}
  a:hover,a:focus{border-color:#ffcc1f;outline:none}a.red{background:#5a1d22;border-color:#7a2a30}
  .ach{display:grid;grid-template-columns:repeat(auto-fill,minmax(150px,1fr));gap:10px}
  .a{padding:12px;background:#1a2232;border:1px solid #2c3446;opacity:.35;color:#c98a55}.a.t-silver{color:#cfd6e0}.a.t-gold{color:#f2c94c}.a.t-platinum{color:#a9e4ff}.a b{color:inherit}.a.got{opacity:1;border-color:#6b5512}.a b span{color:#eef2f8}.a b{display:block;font-size:14px}.a small{font-size:12px;color:#9aa4b8}
  footer{padding:14px;text-align:center;color:#8c96aa;font-size:14px}
  </style></head><body><header><img class="ps" src="${LOGO_URI()}" alt="PREMIUM GAMES" style="height:22px;width:auto;border:0;padding:0;background:none;vertical-align:middle"><h1>${esc(d.name)}</h1><span class="t">تلعب من ${d.mins} دقيقة · ${esc(d.clock)}</span></header>
  <main><div class="card"><h2>اختصارات</h2><a href="#shot">📸 لقطة شاشة (F12)</a><a href="#rec">🎬 سجّل مقطع (F9)</a><a href="#shots">🖼 لقطاتي</a>${d.pms ? '<a href="#pms">🧩 المحتوى (PMS)</a>' : ''}<a href="#friends">👥 الأصدقاء والدردشة</a><a href="#back">↩ ارجع للعبة</a><a class="red" href="#close">■ إغلاق اللعبة</a></div>
  <div class="card"><h2>التروفيات ${all.length ? `(${[...got].filter(id => d.defs[id]).length}/${all.length})` : ''}</h2>${all.length ? `<div class="ach">${all.map(([id, v], i) => [id, v, i]).sort((a, b) => (got.has(b[0]) - got.has(a[0])) || ((O[a[1].tier] ?? 3) - (O[b[1].tier] ?? 3)) || a[2] - b[2]).map(([id, v]) => `<div class="a${got.has(id) ? ' got' : ''} t-${O[v.tier] != null ? v.tier : 'bronze'}"><b>${CUP} ${esc(v.name)}</b><small>${esc(v.desc || '')}</small></div>`).join('')}</div>` : '<p class="t">هذي اللعبة ما فيها تروفيات للحين.</p>'}</div></main>
  <footer>Shift+Tab أو Esc يرجعك للعبة</footer></body></html>`;
}
async function toggleOverlay(key) {
  if (ovWin && !ovWin.isDestroyed()) { closeOverlay(); return; }
  const r = running.get(key); if (!r) return;
  ovKey = key;
  const { screen } = require('electron'), w = gameWins.get(key);
  const b = w && !w.isDestroyed() ? w.getBounds() : screen.getPrimaryDisplay().bounds;
  let defs = {}; try { defs = (((await fetchManifest()).games || {})[r.game] || {}).achievements || {}; } catch (e) {}
  const got = await achievementsFor(r.game);
  ovWin = new BrowserWindow({ ...b, frame: false, transparent: true, alwaysOnTop: true, skipTaskbar: true, resizable: false, show: false, parent: w && !w.isDestroyed() ? w : undefined, webPreferences: { sandbox: true, contextIsolation: true } });
  ovWin.setAlwaysOnTop(true, 'screen-saver');
  ovWin.loadURL('data:text/html;charset=utf-8,' + encodeURIComponent(ovHTML({ pms: fs.existsSync(path.join(pmsDir(key), 'catalog.json')), name: r.name, mins: Math.floor((Date.now() - r.since) / 60000), clock: new Date().toLocaleTimeString('ar-SA-u-nu-latn', { hour: 'numeric', minute: '2-digit' }), defs, got })));
  ovWin.once('ready-to-show', () => { if (ovWin) { ovWin.show(); ovWin.focus(); } });
  ovWin.webContents.on('before-input-event', (e, i) => { if (i.type === 'keyDown' && (i.key === 'Escape' || (i.key === 'Tab' && i.shift))) { e.preventDefault(); closeOverlay(); } });
  ovWin.webContents.on('did-navigate-in-page', async (e, url) => {
    const h = url.split('#')[1], k = ovKey;
    if (h === 'shot') { closeOverlay(); setTimeout(() => screenshot(k), 250); }
    else if (h === 'rec') { closeOverlay(); setTimeout(() => toggleRecord(k), 250); }
    else if (h === 'shots') { closeOverlay(); shell.openPath(path.join(SHOTS(), gameFolder(k))).catch(() => {}); }
    else if (h === 'friends') { closeOverlay(); createMain('friends'); }
    else if (h === 'pms') { closeOverlay(); setTimeout(() => openPms(k, { mode: 'manage' }), 200); }
    else if (h === 'close') { closeOverlay(); stopGame(k); }
    else if (h === 'back') closeOverlay();
  });
  ovWin.on('closed', () => { ovWin = null; });
}
function closeOverlay() { if (ovWin && !ovWin.isDestroyed()) { const w = gameWins.get(ovKey); ovWin.destroy(); if (w && !w.isDestroyed()) w.focus(); } ovWin = null; }
/* ---------------- the console's own files (like a console's system storage) ----------------
   %LOCALAPPDATA%\PremiumStudio\console\
     system.json                 the console screen's settings (wallpaper, sounds, button names, sorting)
     activity.log                everything that happens, one JSON line each (console opened, game started / closed, Home, ...)
     users\<uid>\lists.json      your game lists
     users\<uid>\hq.json         per game: the edition and version you picked in its console menu
     users\<uid>\games.json      per game on the console: sessions, minutes, last played, edition, version
     users\<uid>\activity.json   your last 500 events */
const CS_DIR = PGD.console;
const csUser = () => String((currentUser && currentUser.uid) || 'guest').replace(/[^\w-]/g, '').slice(0, 64) || 'guest';
const CS_FILES = { system: () => path.join(CS_DIR, 'system.json'), lists: () => path.join(CS_DIR, 'users', csUser(), 'lists.json'), hq: () => path.join(CS_DIR, 'users', csUser(), 'hq.json'),
  games: () => path.join(CS_DIR, 'users', csUser(), 'games.json'), activity: () => path.join(CS_DIR, 'users', csUser(), 'activity.json') };
function csRead(name, def) { try { return JSON.parse(fs.readFileSync(CS_FILES[name](), 'utf8')); } catch (e) { return def; } }
function csWrite(name, data) { const f = CS_FILES[name](); try { fs.mkdirSync(path.dirname(f), { recursive: true }); fs.writeFileSync(f + '.tmp', JSON.stringify(data, null, 1)); fs.renameSync(f + '.tmp', f); } catch (e) {} }
function csLog(type, data) {
  const ev = Object.assign({ t: new Date().toISOString(), type, user: csUser() }, data || {});
  try { fs.mkdirSync(CS_DIR, { recursive: true }); fs.appendFileSync(path.join(CS_DIR, 'activity.log'), JSON.stringify(ev) + '\n'); } catch (e) {}
  try { const st = fs.statSync(path.join(CS_DIR, 'activity.log')); if (st.size > 4e6) fs.renameSync(path.join(CS_DIR, 'activity.log'), path.join(CS_DIR, 'activity.old.log')); } catch (e) {}
  const a = csRead('activity', []); a.unshift(ev); csWrite('activity', a.slice(0, 500));
}
// a game started / stopped from the console: its console record
function csGame(game, upd) { const g = csRead('games', {}); g[game] = Object.assign(g[game] || { sessions: 0, minutes: 0 }, upd(g[game] || { sessions: 0, minutes: 0 })); csWrite('games', g); }
ipcMain.handle('cs:get', guard(async name => { if (!CS_FILES[name]) throw new Error('bad file'); return csRead(name, name === 'activity' || name === 'lists' ? [] : {}); }));
ipcMain.handle('cs:set', guard(async (name, data) => { if (!['system', 'lists', 'hq'].includes(name)) throw new Error('read only');
  if (JSON.stringify(data || null).length > 200000) throw new Error('too big'); csWrite(name, data); return true; }));
ipcMain.handle('cs:log', guard(async (type, data) => { if (typeof type !== 'string' || !/^[a-z-]{2,24}$/.test(type)) throw new Error('bad event');
  const d = data && typeof data === 'object' && JSON.stringify(data).length <= 2000 ? data : {}; csLog(type, d); return true; }));

/* ---- the versions of a game that has them (BLOCKFALL: its own version list, like its launcher shows) */
async function gameVersions(gid) {
  const m = ((await fetchManifest()).games || {})[gid]; if (!m || !m.gameManifest) return null;
  const vdir = path.join(bfv(gid).data, 'versions');
  const have = new Set((() => { try { return fs.readdirSync(vdir).filter(id => fs.existsSync(path.join(vdir, id, id + '.json'))); } catch (e) { return []; } })());
  let man = null; try { man = await fetchJSON(m.gameManifest); } catch (e) {}
  if (!man) { try { man = JSON.parse(fs.readFileSync(path.join(vdir, 'version_manifest_v2.json'), 'utf8')); } catch (e) { man = { latest: {}, versions: [] }; } }
  const list = (man.versions || []).map(v => ({ id: v.id, type: v.type || 'release', title: v.title || '', notes: (v.notes || []).slice(0, 8), time: v.releaseTime || v.time || '', size: v.size || 0, installed: have.has(v.id) }));
  for (const id of have) if (!list.some(v => v.id === id)) list.push({ id, type: 'release', title: '', notes: [], time: '', size: 0, installed: true, offline: true });
  return { latest: (man.latest && man.latest.release) || (list[0] || {}).id || '', versions: list };
}
ipcMain.handle('ps:gameVersions', guard(async gid => { if (!validId(gid)) throw new Error('bad id'); return gameVersions(gid); }));

/* ---------------- console mode while a game runs (like a PS5) ----------------
   The console screen tells us when it's open. Games started from it run full screen without a launcher. The controller's
   Home button (PS button; on Xbox pads View + Menu together, as Windows keeps the Xbox button for itself) opens the
   Control Center over the game; held, it goes to the console's home screen while the game keeps running.
   A tiny always-on-top window reads the controller, so Home works over games in their own program too. */
let consoleOn = false, ccWin = null, ccKey = '', padWin = null, lastHome = 0;
ipcMain.handle('ps:setConsole', guard(async on => { const was = consoleOn; if (was !== !!on) csLog(on ? 'console-open' : 'console-close', {}); consoleOn = !!on; syncPadWatch(); if (!consoleOn) closeCC();
  if (was !== consoleOn) systemSwitched(); return true; }));
// the page now shows the other system: its installs, its running games and its downloads
function systemSwitched() {
  for (const [k, p] of progNow) { if (isCon(k) !== consoleOn) send('ps:progress', { id: plainKey(k), phase: 'clear' }); else send('ps:progress', { ...p, id: plainKey(k) }); }
  send('ps:installed-changed', {}); runningChanged(); engineChanged();
}
// the console's apps, by their keys in the console system
const TV_KEY = 'youtube' + CON, ENG_KEY = 'premium-engine' + CON;
let frontKey = '';   // the game / app the player last went into (Home opens the Control Center over it)
function gameWindowOf(key) { if (key === TV_KEY) return tvWin && !tvWin.isDestroyed() ? tvWin : null; const w = gameWins.get(key); return w && !w.isDestroyed() ? w : null; }
// the game the player is in: the focused game window, else the newest running game
function currentGame() {
  for (const [k, w] of gameWins) if (w && !w.isDestroyed() && w.isFocused()) return k;
  if (tvWin && !tvWin.isDestroyed() && tvWin.isFocused() && running.has(TV_KEY)) return TV_KEY;
  const ok = k => running.has(k) && !stopping.has(k) && isCon(k) === consoleOn;
  if (ok(frontKey)) return frontKey;
  const ks = [...running.keys()].filter(ok); return ks[ks.length - 1] || '';
}
// front: the program in front when Home was pressed (PremiumPad tells), so Home acts on what the player sees
function homePressed(long, native, front) {
  const now = Date.now(); if (now - lastHome < 450) return; lastHome = now;
  if (ccWin && !ccWin.isDestroyed()) { const k = ccKey; closeCC(); if (long) consoleHome(k); csLog('home', { long: !!long, to: long ? 'home' : 'game' }); return; }
  if (front && front !== process.pid) {   // not one of Premium Games' own windows
    let k = ''; for (const [key, c] of pgeProcs) if (c && c.exitCode === null && c.pid === front && running.has(key)) k = key;
    if (k) { frontKey = k; csLog('home', { long: !!long, game: (running.get(k) || {}).game || k }); if (long) consoleHome(k); else openCC(k); return; }
    consoleHome(''); return;   // another program in front: Home always brings the console back
  }
  const fw = BrowserWindow.getFocusedWindow();
  if (fw && fw === mainWin) { if (native) mainWin.webContents.send('bp:guide', { long: !!long }); return; }   // the console screen: its own Control Center
  // over a game or an app (YouTube, Premium Engine): its Control Center / the home screen. Nothing of the console's in
  // front (another program, nothing running): Home always brings the console back
  const k = currentGame(); if (!k) { if (consoleOn) consoleHome(''); return; }
  csLog('home', { long: !!long, game: (running.get(k) || {}).game || k });
  if (long) consoleHome(k); else openCC(k);
}
function focusGame(key) {
  if (running.has(key)) frontKey = key;
  const w = gameWindowOf(key);
  if (w) { if (w.isMinimized()) w.restore(); w.show(); if (w.consoleMode) w.setFullScreen(true); w.focus(); return; }
  const g = readReg()[key];   // a game in its own program: ask it to come to the front
  if (g && g.type === 'bf-launcher') { try { fs.writeFileSync(path.join(bfv(g.game || key).data, 'premium_cmd.json'), JSON.stringify({ cmd: 'focus', at: Date.now() })); } catch (e) {} }
  const c = pgeProcs.get(key); if (c && c.exitCode === null) focusPid(c.pid);
}
// the console's home screen over the running game (the game keeps running behind it)
function consoleHome(key, page) {
  const w = mainWin && !mainWin.isDestroyed() ? mainWin : createMain('bigpicture');
  if (w.isMinimized()) w.restore(); w.show(); w.setFullScreen(true); w.focus();
  w.webContents.send('bp:home', { key: plainKey(key || ''), page: page || '' });
}
// the controller watcher: PremiumPad.exe (SDL, reads every controller in the background, also the real Xbox button),
// or - when it's missing (development) - a 1 x 1 px see-through window that reads the controller through Chromium
let lastFocused = '', padFront = 0, padProc = null, padDown = 0, padLongT = null, padLong = false, padKind = '';
const PAD_EXE = () => app.isPackaged ? path.join(process.resourcesPath, 'PremiumPad.exe') : path.join(__dirname, 'build', 'PremiumPad.exe');
function startPadProc() {
  if (padProc || process.platform !== 'win32' || !fs.existsSync(PAD_EXE())) return !!padProc;
  let p; try { p = padProc = require('child_process').spawn(PAD_EXE(), [], { stdio: ['pipe', 'pipe', 'ignore'], windowsHide: true }); } catch (e) { padProc = null; return false; }
  let buf = '';
  p.stdin.on('error', () => {});
  p.stdout.on('data', d => { if (p !== padProc) return; buf += d; let i; while ((i = buf.indexOf('\n')) >= 0) { const line = buf.slice(0, i).trim(); buf = buf.slice(i + 1); padLine(line); } });
  p.on('error', () => {});
  p.on('exit', () => { if (p !== padProc) return; padProc = null; padDown = 0; clearTimeout(padLongT); if (mainWin && !mainWin.isDestroyed()) mainWin.webContents.send('bp:nativePad', false); syncPadWatch(); });
  if (mainWin && !mainWin.isDestroyed()) mainWin.webContents.send('bp:nativePad', true);
  return true;
}
function padLine(line) {
  if (line === 'ready') { if (mainWin && !mainWin.isDestroyed()) mainWin.webContents.send('bp:nativePad', true); return; }
  if (line.startsWith('pad ')) { padKind = line.split(' ')[1]; return; }
  if (line.startsWith('focused ')) { lastFocused = line; return; }
  const hm = /^home 1(?: (\d+))?$/.exec(line);   // "home 1 <pid of the program in front>"
  if (hm && !padDown) { padDown = Date.now(); padFront = +(hm[1] || 0); padLong = false; clearTimeout(padLongT); padLongT = setTimeout(() => { if (padDown) { padLong = true; homePressed(true, true, padFront); } }, 600); }
  else if (line === 'home 0' && padDown) { padDown = 0; clearTimeout(padLongT); if (!padLong) homePressed(false, true, padFront); }
}
const nativePad = () => !!padProc;
ipcMain.handle('ps:nativePad', guard(async () => nativePad()));
global.__psTest = Object.assign(global.__psTest || {}, { padProc: () => padProc, padPress: () => { if (padProc) padProc.stdin.write('test\n'); }, padLine, pgeProc: k => pgeProcs.get(k), granted: () => [...granted], lastFocused: () => lastFocused });
function syncPadWatch() {
  if (consoleOn) startPadProc(); else if (padProc) { try { padProc.stdin.end(); padProc.kill(); } catch (e) {} padProc = null; }
  const need = consoleOn && running.size > 0 && !padProc;
  if (!need) { if (padWin && !padWin.isDestroyed()) padWin.destroy(); padWin = null; return; }
  if (padWin && !padWin.isDestroyed()) return;
  padWin = new BrowserWindow({ width: 1, height: 1, x: 0, y: 0, frame: false, transparent: true, focusable: false, skipTaskbar: true, alwaysOnTop: true, resizable: false, show: false, hasShadow: false,
    webPreferences: { preload: path.join(__dirname, 'pad-preload.js'), contextIsolation: true, sandbox: true, backgroundThrottling: false } });
  padWin.setAlwaysOnTop(true, 'screen-saver'); padWin.setIgnoreMouseEvents(true);
  padWin.loadURL('data:text/html;charset=utf-8,<html><body style="margin:0;background:transparent"></body></html>');
  padWin.once('ready-to-show', () => padWin && !padWin.isDestroyed() && padWin.showInactive());
  padWin.on('closed', () => { padWin = null; });
}
ipcMain.on('pad:home', (e, long) => { if (padWin && e.sender === padWin.webContents && !nativePad()) homePressed(!!long); });

/* the Control Center over a game */
const coverOf = gid => { try { return 'data:image/png;base64,' + fs.readFileSync(path.join(COVERS, gid + '.png')).toString('base64'); } catch (e) { return ''; } };
async function ccData(key) {
  const r = running.get(key) || {}, reg = readReg(), g = reg[key] || {}, w = gameWindowOf(key);
  let defs = {}; try { defs = (((await fetchManifest()).games || {})[r.game] || {}).achievements || {}; } catch (e) {}
  const got = Object.keys(defs).length ? await achievementsFor(r.game) : [];
  let con = null;   // notifications, friends and profile come from the console screen
  try { if (mainWin && !mainWin.isDestroyed()) con = await Promise.race([mainWin.webContents.executeJavaScript('window.__bpCC ? window.__bpCC() : null'), new Promise(res => setTimeout(() => res(null), 1200))]); } catch (e) {}
  const games = [...running].filter(([k]) => isCon(k) === isCon(key)).map(([k, v]) => ({ key: k, name: v.name || k, cover: coverOf(v.game), since: v.since }));
  return { key, pms: fs.existsSync(path.join(pmsDir(key), 'catalog.json')), name: r.name || g.name || key, game: r.game, cover: coverOf(r.game), since: r.since || Date.now(),
    trophies: { all: Object.keys(defs).length, got: got.filter(id => defs[id]).length, list: Object.entries(defs).map(([id, v]) => ({ name: v.name, tier: v.tier || 'bronze', got: got.includes(id) })).sort((a, b) => b.got - a.got).slice(0, 6) },
    running: games, muted: w ? w.webContents.isAudioMuted() : false, canMute: !!w, recording: recLive && recKey === key, con: con || {} };
}
async function openCC(key) {
  if (ccWin && !ccWin.isDestroyed()) return;
  ccKey = key;
  const { screen } = require('electron'), w = gameWindowOf(key);
  const b = w ? w.getBounds() : screen.getPrimaryDisplay().bounds;
  ccWin = new BrowserWindow({ ...b, frame: false, transparent: true, alwaysOnTop: true, skipTaskbar: true, resizable: false, show: false, hasShadow: false, backgroundColor: '#00000000',
    webPreferences: { preload: path.join(__dirname, 'cc-preload.js'), contextIsolation: true, sandbox: true, backgroundThrottling: false } });
  ccWin.setAlwaysOnTop(true, 'screen-saver');
  ccWin.loadFile(path.join(__dirname, 'cc.html'));
  ccWin.once('ready-to-show', () => { if (ccWin && !ccWin.isDestroyed()) { ccWin.show(); ccWin.focus(); } });
  ccWin.on('closed', () => { ccWin = null; });
  if (w) w.webContents.send('game:paused', true);
}
function closeCC() {
  if (!ccWin || ccWin.isDestroyed()) { ccWin = null; return; }
  const k = ccKey; ccWin.destroy(); ccWin = null;
  const w = gameWindowOf(k); if (w) { w.webContents.send('game:paused', false); w.focus(); } else if (k) focusGame(k);
}
ipcMain.handle('cc:data', guard(async () => ccKey ? Object.assign(await ccData(ccKey), { nativePad: nativePad(), padKind }) : null));
ipcMain.handle('cc:act', guard(async (what, arg) => {
  const k = ccKey, w = gameWindowOf(k); csLog('cc', { what, arg: typeof arg === 'string' ? arg : '', game: (running.get(k) || {}).game || k });
  if (what === 'close') { closeCC(); return true; }
  if (what === 'home') { ccWin && ccWin.destroy(); ccWin = null; consoleHome(k, typeof arg === 'string' ? arg : ''); return true; }
  if (what === 'switch') { ccWin && ccWin.destroy(); ccWin = null; if (arg === 'home') consoleHome(k); else if (running.has(arg)) focusGame(arg); return true; }
  if (what === 'stop') { ccWin && ccWin.destroy(); ccWin = null; consoleHome(k); stopGame(k); return true; }
  if (what === 'pms') { closeCC(); setTimeout(() => openPms(k, { mode: 'manage' }), 200); return true; }
  if (what === 'shot') { closeCC(); setTimeout(() => screenshot(k), 300); return true; }
  if (what === 'rec') { closeCC(); setTimeout(() => toggleRecord(k), 300); return true; }
  if (what === 'mute') { if (w) w.webContents.setAudioMuted(!w.webContents.isAudioMuted()); return w ? w.webContents.isAudioMuted() : false; }
  if (what === 'power') { if (['sleep', 'restart', 'shutdown', 'quit'].includes(arg)) { closeCC(); await power(arg); } return true; }
  throw new Error('bad action');
}));
// games in their own program (BLOCKFALL) get F12 and Shift+Tab while they run
function gameKeys(on) {
  const { globalShortcut } = require('electron');
  try {
    if (on) {
      const bf = () => [...running.keys()].find(k => ['bf-launcher', 'pge'].includes((readReg()[k] || {}).type));
      if (!globalShortcut.isRegistered('F12')) globalShortcut.register('F12', () => { const k = bf(); if (k) screenshot(k); });
      if (!globalShortcut.isRegistered('Shift+Tab')) globalShortcut.register('Shift+Tab', () => { const k = bf(); if (k) { if (consoleOn) homePressed(false); else toggleOverlay(k); } });
      if (!globalShortcut.isRegistered('F9')) globalShortcut.register('F9', () => { const k = bf(); if (k) toggleRecord(k); });
    } else { globalShortcut.unregister('F12'); globalShortcut.unregister('Shift+Tab'); globalShortcut.unregister('F9'); }
  } catch (e) {}
}

/* ---------------- "Starting game" window (like Steam's) ---------------- */
const COVERS = path.join(app.getPath('userData'), 'covers');
let splash = null, splashKey = '';
function splashHTML(name, cover) {
  const esc = t => String(t).replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));
  return `<!doctype html><html dir="rtl"><head><meta charset="utf-8"><style>
  *{box-sizing:border-box;margin:0}body{font-family:"Segoe UI",Tahoma,sans-serif;background:#1b2130;color:#e8ecf3;height:100vh;display:flex;gap:20px;padding:18px;border:1px solid #2c3446;-webkit-app-region:drag;user-select:none;overflow:hidden}
  .art{width:150px;flex:none;background:#0b0f16 center/cover no-repeat;border:1px solid #2c3446;${cover ? `background-image:url("${cover}")` : 'background-image:linear-gradient(135deg,#ffcc1f,#ff7a1f)'}}
  .side{flex:1;display:flex;flex-direction:column;min-width:0}
  small{color:#9aa4b8;font-size:14px}h1{font-size:26px;margin:6px 0 16px;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
  #st{color:#9aa4b8;letter-spacing:.12em;font-size:13px;font-weight:600}
  .bar{height:4px;background:#0b0f16;margin-top:10px;overflow:hidden}.bar i{display:block;height:100%;width:30%;background:#ffcc1f;animation:a 1.2s infinite ease-in-out}
  @keyframes a{0%{transform:translateX(120%)}100%{transform:translateX(-340%)}}
  a{-webkit-app-region:no-drag;cursor:pointer;font:inherit;text-decoration:none;text-align:center}
  .open{margin-top:auto;background:#2c3650;color:#e8ecf3;border:0;padding:11px;font-size:14px}.open:hover{background:#38446a}
  .x{position:absolute;top:8px;left:10px;background:none;border:0;color:#9aa4b8;font-size:18px}.x:hover{color:#fff}
  .ps{position:absolute;bottom:8px;left:12px;font:700 11px sans-serif;color:#5c667a}.ps b{color:#ffcc1f}
  </style></head><body><a class="x" href="#close">✕</a><div class="art"></div>
  <div class="side"><small>جاري تشغيل اللعبة</small><h1>${esc(name)}</h1><div id="st">يتحقق من التحديثات…</div><div class="bar"><i></i></div>
  <a class="open" href="#open">افتح Premium Games</a></div></body></html>`;
}
function showSplash(key) {
  closeSplash();
  const g = readReg()[key]; if (!g) return;
  let cover = ''; try { cover = 'data:image/png;base64,' + fs.readFileSync(path.join(COVERS, (g.game || key.split('--')[0]) + '.png')).toString('base64'); } catch (e) {}
  splashKey = key;
  splash = new BrowserWindow({ width: 560, height: 240, frame: false, resizable: false, alwaysOnTop: true, skipTaskbar: false, show: false, backgroundColor: '#1b2130', title: g.name, icon: ICON,
    webPreferences: { sandbox: true, contextIsolation: true } });
  splash.loadURL('data:text/html;charset=utf-8,' + encodeURIComponent(splashHTML(g.name, cover)));
  splash.once('ready-to-show', () => splash && splash.show());
  splash.webContents.on('did-navigate-in-page', (e, url) => { const h = url.split('#')[1]; if (h === 'open') { closeSplash(); createMain('library'); } else if (h === 'close') closeSplash(); });
  splash.on('closed', () => { splash = null; });
  setTimeout(() => { if (splashKey === key) closeSplash(); }, 45000);   // never hang around
}
function splashStatus(t) { if (splash && !splash.isDestroyed()) splash.webContents.executeJavaScript(`document.getElementById('st').textContent=${JSON.stringify(t)}`).catch(() => {}); }
function closeSplash() { splashKey = ''; if (splash && !splash.isDestroyed()) splash.destroy(); splash = null; }
ipcMain.handle('ps:gameIcons', guard(async () => { const out = {}; try { for (const f of fs.readdirSync(ICONS)) if (f.endsWith('.png') && f.length < 80) out[f.slice(0, -4)] = 'data:image/png;base64,' + fs.readFileSync(path.join(ICONS, f)).toString('base64'); } catch (e) {} return out; }));
ipcMain.handle('ps:setCover', guard(async (id, dataUrl) => {
  if (!validId(id) || typeof dataUrl !== 'string' || !dataUrl.startsWith('data:image/png;base64,') || dataUrl.length > 3e6) return false;
  await fsp.mkdir(COVERS, { recursive: true }); await fsp.writeFile(path.join(COVERS, id + '.png'), Buffer.from(dataUrl.split(',')[1], 'base64')); return true;
}));

// The black screen: when a game or an app (the engine) opens, the screen fades to black; once its window is fully open
// (it says so, or its window is shown) the black fades away and the game is there. It never stays: at most `maxMs`.
let blackWin = null, blackFor = '', blackTimer = 0, blackAnim = 0, blackGen = 0;
function blackFade(w, from, to, ms, done) { clearInterval(blackAnim); const t0 = Date.now();
  blackAnim = setInterval(() => { if (!w || w.isDestroyed()) { clearInterval(blackAnim); return; } const k = Math.min(1, (Date.now() - t0) / ms), e = k * k * (3 - 2 * k);
    try { w.setOpacity(from + (to - from) * e); } catch (er) {} if (k >= 1) { clearInterval(blackAnim); if (done) done(); } }, 16); }
function blackIn(key, maxMs, opt) { opt = opt || {};
  try {
    if (blackWin && !blackWin.isDestroyed()) { blackFor = key; blackGen++; clearTimeout(blackTimer); try { blackWin.setAlwaysOnTop(true, 'screen-saver'); blackWin.moveTop(); } catch (e) {} blackTimer = setTimeout(() => blackDone(key), maxMs || 20000);
      const w = blackWin; let from = 1; try { from = w.getOpacity(); } catch (e) {} blackFade(w, from, 1, from >= .99 ? 1 : (opt.inMs || 450), () => { if (opt.onFull) opt.onFull(); }); return; }
    const { screen } = require('electron'); const ref = mainWin && !mainWin.isDestroyed() && mainWin.isVisible() ? mainWin.getBounds() : null;
    const d = (ref ? screen.getDisplayMatching(ref) : screen.getDisplayNearestPoint(screen.getCursorScreenPoint())).bounds;
    const w = blackWin = new BrowserWindow({ x: d.x, y: d.y, width: d.width, height: d.height, frame: false, resizable: false, movable: false, minimizable: false, maximizable: false, focusable: false,
      skipTaskbar: true, hasShadow: false, alwaysOnTop: true, show: false, backgroundColor: '#000000', opacity: 0, enableLargerThanScreen: true, webPreferences: { sandbox: true, contextIsolation: true } });
    blackFor = key; blackGen++; w.setIgnoreMouseEvents(true); w.setBounds(d); try { w.setAlwaysOnTop(true, 'screen-saver'); } catch (e) {}   // over full-screen windows too (leaving the console: it is full screen)
    w.loadURL('data:text/html,<html style="background:%23000;cursor:none"><body></body></html>');
    w.once('ready-to-show', () => { if (w.isDestroyed()) return; w.showInactive(); try { if (splash && !splash.isDestroyed()) splash.moveTop(); if (opt.top && opt.top()) opt.top().moveTop(); } catch (e) {} blackFade(w, 0, 1, opt.inMs || 450, () => { if (opt.onFull) opt.onFull(); }); });
    w.on('closed', () => { if (blackWin === w) { blackWin = null; blackFor = ''; } });
    clearTimeout(blackTimer); blackTimer = setTimeout(() => blackDone(key), maxMs || 20000);
  } catch (e) { blackWin = null; }
}
function blackDone(key, delay, outMs) {
  if (!blackWin || (key && blackFor && key !== blackFor)) return; const w = blackWin; blackFor = '';
  clearTimeout(blackTimer); blackTimer = 0;
  const gen = blackGen; setTimeout(() => { if (w.isDestroyed() || gen !== blackGen) return; let from = 1; try { from = w.getOpacity(); } catch (e) {} blackFade(w, from, 0, outMs || 700, () => { if (blackWin === w) blackWin = null; try { w.destroy(); } catch (e) {} }); }, delay || 0);
}
// A message as a black square in the middle of the screen, its words centred (instead of Windows' grey rectangle).
// It comes in and goes out softly; resolves with the button pressed (its index), or the last one when closed.
function blackBox(title, msg, buttons) {
  const fade = (w, from, to, ms, cb) => { const t0 = Date.now(); const iv = setInterval(() => { if (w.isDestroyed()) { clearInterval(iv); return; } const k = Math.min(1, (Date.now() - t0) / ms), e = k * k * (3 - 2 * k); try { w.setOpacity(from + (to - from) * e); } catch (er) {} if (k >= 1) { clearInterval(iv); if (cb) cb(); } }, 16); };
  return new Promise(res => {
    let done = false; const finish = i => { if (done) return; done = true; res(i); try { if (!w.isDestroyed()) fade(w, 1, 0, 220, () => { try { w.destroy(); } catch (e) {} }); } catch (e) {} };
    const esc = t => String(t).replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c])).replace(/\n/g, '<br>');
    const html = `<!doctype html><html dir="rtl"><head><meta charset="utf-8"><style>
*{box-sizing:border-box;margin:0}html,body{background:transparent;width:100%;height:100%;color:#fff;overflow:hidden;user-select:none;font-family:'Segoe UI',Tahoma,sans-serif}
body{padding:0}.box{width:100%;height:100%;background:#000;border-radius:22px;display:flex;flex-direction:column;align-items:center;justify-content:center;text-align:center;padding:34px;gap:18px;-webkit-app-region:drag}
h1{font-size:24px;font-weight:700;line-height:1.4}p{font-size:16px;color:#c9c9c9;line-height:1.8}
.b{display:flex;gap:12px;justify-content:center;margin-top:10px;-webkit-app-region:no-drag}
a{min-width:120px;padding:11px 18px;border:1.5px solid #fff;border-radius:6px;color:#fff;text-decoration:none;font-size:15px;transition:background .15s,color .15s}
a:first-child{background:#fff;color:#000}a:hover{background:#ddd;color:#000}</style></head><body><div class="box">
<h1>${esc(title)}</h1><p>${esc(msg)}</p><div class="b">${buttons.map((t, i) => `<a href="#b${i}">${esc(t)}</a>`).join('')}</div></div>
<script>addEventListener('keydown',e=>{if(e.key==='Escape')location.hash='b${buttons.length - 1}';if(e.key==='Enter')location.hash='b0';});</script></body></html>`;
    const S = 440, w = new BrowserWindow({ width: S, height: S, frame: false, resizable: false, minimizable: false, maximizable: false, alwaysOnTop: true, show: false, opacity: 0, transparent: true, hasShadow: false,   // see-through window: only the rounded black square shows
      backgroundColor: '#00000000', title: title, icon: ICON, skipTaskbar: false, webPreferences: { sandbox: true, contextIsolation: true } });
    w.setAlwaysOnTop(true, 'screen-saver'); w.center();
    w.loadURL('data:text/html;charset=utf-8,' + encodeURIComponent(html));
    w.once('ready-to-show', () => { if (w.isDestroyed()) return; w.show(); w.focus(); fade(w, 0, 1, 220); });
    w.webContents.on('did-navigate-in-page', (e, url) => { const m = /#b(\d+)$/.exec(url); if (m) finish(+m[1]); });
    w.on('closed', () => finish(buttons.length - 1));
  });
}
// Like Steam: a game starts only for the signed-in account that owns it. The store's library (users/<uid>/library) is asked each
// time; without internet the last check counts for 14 days. Not owned: "buy the game first" and its store page opens.
const OWN_FILE = path.join(app.getPath('userData'), 'owned-check.json');
const OWNED_OK = ['free', 'paid', 'granted', 'plus'];
async function ownsGame(game) {
  if (!currentUser || !currentUser.uid) return { ok: false, why: 'signin' };
  let cache = {}; try { cache = JSON.parse(fs.readFileSync(OWN_FILE, 'utf8')); } catch (e) {}
  const ck = currentUser.uid + ':' + game, page = (currentUser.owned || {})[game], pageOwns = Array.isArray(page) && page.length > 0;
  const keep = own => { if (own) cache[ck] = Date.now(); else delete cache[ck]; try { fs.writeFileSync(OWN_FILE, JSON.stringify(cache)); } catch (e) {} };
  // a free game (every edition costs nothing): signed in is enough, like Steam's free-to-play games
  let man = null; try { man = ((await fetchManifest()).games || {})[game] || null; } catch (e) {}
  if (man && man.free === true) { keep(true); return { ok: true }; }
  // the store's library, only this game's entries (a few reads, not the whole library)
  let state = 'offline', own = false;   // offline: no answer at all; server: Firestore answered with an error (busy, over its daily limit)
  try {
    const t = await fbToken();
    if (!t) state = 'server';
    else {
      const body = { structuredQuery: { from: [{ collectionId: 'library' }], where: { fieldFilter: { field: { fieldPath: 'game' }, op: 'EQUAL', value: { stringValue: game } } }, limit: 10 } };
      const r = await Promise.race([net.fetch(`https://firestore.googleapis.com/v1/${FB_DB}/users/${currentUser.uid}:runQuery`, { method: 'POST', headers: { authorization: 'Bearer ' + t, 'content-type': 'application/json' }, body: JSON.stringify(body) }),
        new Promise((_, rej) => setTimeout(() => rej(new Error('timeout')), 8000))]);
      if (r.ok) { state = 'online'; const j = await r.json(); for (const x of j || []) { const f = (x.document || {}).fields || {}; if (fv(f.game) === game && OWNED_OK.includes(fv(f.status))) own = true; } }
      else state = 'server';
    }
  } catch (e) {}
  if (state === 'online') { if (!own && pageOwns) own = true;   // shared with them by family (the store knows)
    keep(own); return { ok: own, why: own ? '' : 'buy' }; }
  // no answer: what the store showed this session, then the last check (14 days)
  if (pageOwns) { keep(true); return { ok: true, offline: true }; }
  if (cache[ck] && Date.now() - cache[ck] < 14 * 864e5) return { ok: true, offline: true };
  if (state === 'server') return { ok: false, why: 'server' };
  return { ok: false, why: cache[ck] ? 'offline-old' : 'offline' };
}
async function checkOwned(id) {
  const g = installedNow()[id]; if (!g) return;
  const game = g.game || plainKey(id).split('--')[0];
  if (!app.isPackaged && process.env.PS_E2E) return;   // the tests (run unpackaged) play games that no account owns
  const r = await ownsGame(game); if (r.ok) return;
  const title = r.why === 'buy' ? 'لا تملك هذه اللعبة' : r.why === 'signin' ? 'سجّل دخولك' : 'لم نتمكن من التحقق من الملكية';
  const msg = r.why === 'buy' ? 'هذا الحساب لا يملك هذه اللعبة.\nلو تكررت محاولات السرقة قد تتعرض للمساءلة القانونية.' : r.why === 'signin' ? 'سجّل دخولك بحسابك أولاً عشان تلعب.' : 'تأكد من اتصال الإنترنت.';
  const b = await blackBox(title, msg, r.why === 'buy' ? ['افتح صفحة اللعبة', 'إلغاء'] : r.why === 'signin' ? ['سجّل الدخول', 'إلغاء'] : ['حسناً']);
  if (b === 0 && (r.why === 'buy' || r.why === 'signin')) { wakeStore(false); GM.asleep = false; createMain(r.why === 'buy' ? game : ''); }
  const err = new Error(msg); err.owned = false; throw err;
}
async function launchWithUpdate(id, edition, opts) {
  const g = installedNow()[id];
  if (g && !running.has(id) && !gameWins.has(id)) await checkOwned(id);
  const pb = g && parentalBlocks(g.game || id.split('--')[0]); if (pb) { flash('🔒 ' + pb); throw new Error(pb); }
  if (g && !running.has(id) && !isCon(id)) showSplash(id);
  if (g && !running.has(id) && !gameWins.has(id) && !isCon(id)) blackIn(id, g.type === 'pge' ? 7000 : 30000);   // the console has its own full-screen start
  if (g && (g.type === 'manifest' || g.type === 'pge') && !busy.has(id) && !running.has(id)) {
    try {   // compulsory: an out-of-date game is updated before it starts, like Steam
      const m = ((await fetchManifest()).games || {})[g.game];
      if (m && JSON.stringify(m.account || null) !== JSON.stringify(readReg()[id].account || null)) { const reg = readReg(); reg[id].account = m.account || undefined; await writeReg(reg); }
      if (m) { const l = await latestOf(m); if (l.version && (!g.version || newerVersion(l.version, g.version))) { splashStatus('يحمّل التحديث ' + l.version + '…'); await install(id); } }
    } catch (e) { /* offline: play the copy we have */ }
  }
  if (g && g.type === 'bf-launcher' && !running.has(id)) { splashStatus('يتحقق من التحديثات…'); try { await Promise.race([bfAppUpdate(((await fetchManifest()).games || {})[g.game] || ((await fetchManifest()).games || {}).blockfall, g.game), new Promise(r => setTimeout(r, 15000))]); } catch (e) {} }
  if (g && g.type === 'manifest' && !running.has(id)) { splashStatus('يجيب حفظك من السحابة…'); try { await cloudPull(id); } catch (e) {} }
  splashStatus('جاري التشغيل');
  try { const reg = readReg(); if (reg[id]) { reg[id].lastPlayed = Date.now(); await writeReg(reg); } } catch (e) {}
  try { launchGame(id, edition, opts); } catch (e) { closeSplash(); blackDone(id); throw e; }
}
function launchGame(id, edition, opts) {
  const ver = (opts && opts.version) || '';
  const g = installedNow()[id];
  if (!g) throw new Error('اللعبة مو مثبتة');
  if (g.type === 'bf-launcher') {
    if (running.has(id)) { focusGame(id); return; }   // already playing: back to it
    // One install serves every owned edition: the launcher reads what you own from premium_account.json and you pick inside it.
    // From console mode the launcher is skipped: the game starts straight away, full screen, in the edition picked on the console.
    const V = bfv(g.game || id);
    writeBfAccount();
    try { fs.rmSync(path.join(V.data, 'premium_cmd.json'), { force: true }); } catch (e) {}
    const ed = EDITIONS.includes(edition) ? edition : '';
    try { fs.mkdirSync(V.data, { recursive: true }); fs.writeFileSync(path.join(V.data, 'premium_launch.json'), JSON.stringify({ console: consoleOn, edition: ed, version: ver, at: Date.now() })); } catch (e) {}
    const { spawn } = require('child_process');
    // console mode: the console version - no launcher window, straight into the game in the edition and version picked on the console
    const child = spawn(V.exe, ['--premium', ...(consoleOn ? ['--console'] : []), ...(consoleOn && ed ? ['--edition=' + ed] : []), ...(consoleOn && ver ? ['--version=' + ver] : [])], { cwd: V.dir, detached: true, stdio: 'ignore' });
    if (consoleOn) { const game = g.game || id; csLog('game-start', { game, key: id, edition: ed, version: ver, from: 'console' }); csGame(game, r => ({ sessions: r.sessions + 1, last: Date.now(), edition: ed || r.edition, version: ver || r.version })); }
    // the starting window stays until BLOCKFALL shows up
    (async () => { const t0 = Date.now(); while (splashKey === id && Date.now() - t0 < 30000) { await new Promise(r => setTimeout(r, 700)); if (await bfAlive(g.game || id)) break; } if (splashKey === id) closeSplash(); blackDone(id, 400); })();
    child.unref();
    markRunning(id);
    return;
  }
  if (g.type === 'pge') { launchPge(id, g); return; }
  if (gameWins.has(id) && !gameWins.get(id).isDestroyed()) { focusGame(id); return; }
  const cm = isCon(id);   // the console's own install: full screen like a console game, no window frame
  const w = new BrowserWindow({
    width: 1600, height: 900, backgroundColor: '#000000', title: g.name, icon: path.join(gameDir(id, g), g.icon || 'icon.ico'),
    autoHideMenuBar: true, show: false, frame: !cm, fullscreen: cm,
    webPreferences: { preload: path.join(__dirname, 'game-preload.js'), contextIsolation: false, sandbox: false, nodeIntegration: false, backgroundThrottling: false }
  });
  w.setMenu(null); w.consoleMode = cm;
  w.once('ready-to-show', () => { if (cm) { w.setFullScreen(true); w.show(); w.focus(); } else { w.maximize(); w.show(); } if (splashKey === id) closeSplash(); blackDone(id, 350); });
  w.webContents.setWindowOpenHandler(({ url }) => { openExternal(url); return { action: 'deny' }; });
  w.webContents.on('before-input-event', (e, input) => {
    if (input.type !== 'keyDown') return;
    if (input.key === 'F11') { if (!w.consoleMode) w.setFullScreen(!w.isFullScreen()); e.preventDefault(); }
    else if (input.key === 'F12') { e.preventDefault(); screenshot(id); }
    else if (input.key === 'F9') { e.preventDefault(); toggleRecord(id); }
    else if (input.key === 'Tab' && input.shift) { e.preventDefault(); if (w.consoleMode) homePressed(false); else toggleOverlay(id); }
  });
  const qs = [...(g.edition === 'demo' ? ['demo=1'] : []), ...(cm ? ['console=1'] : [])], q = qs.length ? '?' + qs.join('&') : '';
  if (cm) { const game = g.game || id.split('--')[0]; csLog('game-start', { game, key: id, edition: g.edition || '', from: 'console' }); csGame(game, r => ({ sessions: r.sessions + 1, last: Date.now(), edition: g.edition || r.edition })); }
  w.loadURL(`psgame://${id}/${g.entry}${q}`);
  // leaving the game: the screen fades to black over it, the game closes under the black, then the black fades away
  let leaving = false; w.on('close', e => { if (leaving || quitting) return; e.preventDefault(); leaving = true;
    blackIn('exit:' + id, 8000, { inMs: 600, onFull: () => { try { if (!w.isDestroyed()) w.close(); } catch (er) {} } }); setTimeout(() => { try { if (!w.isDestroyed()) w.close(); } catch (er) {} }, 1500); });
  // the game page hands over its saved data as it unloads (game-preload.js); it goes to the account after the window closes
  w.on('closed', () => { gameWins.delete(id); blackDone('exit:' + id, 350, 900); const snap = lastSave.get(id); lastSave.delete(id);
    if (snap) { const p = cloudPush(id, snap).catch(() => {}); pushing.set(id, p); p.finally(() => pushing.delete(id)); }
    markStopped(id); });
  gameWins.set(id, w);
  markRunning(id);
}

// A Premium Engine game: its own program. It's told it runs from Premium Games (and on the console or the PC),
// and writes its trophies to an events file that is read here and put on the player's account.
const pgeProcs = new Map();   // install key -> child process
// a game's server running on this PC (the game starts it in the background; see its desk.js): stop it the way the game does
async function stopPgeServer(game) {
  const dn = PGE_ACCOUNT[game]; if (!dn) return; const sd = path.join(SAVES_OF(dn), 'server');
  let r = null; try { r = JSON.parse(fs.readFileSync(path.join(sd, 'running.json'), 'utf8')); } catch (e) { return; }
  const alive = pid => { try { process.kill(pid, 0); return true; } catch (e) { return e.code === 'EPERM'; } };
  if (!r || !r.pid || !alive(r.pid)) return;
  try { fs.writeFileSync(path.join(sd, 'stop'), '1'); } catch (e) { return; }
  for (let i = 0; i < 60 && alive(r.pid); i++) await new Promise(res => setTimeout(res, 500));
  if (alive(r.pid)) { try { process.kill(r.pid); } catch (e) {} }
  flash('🖥 السيرفر اللي على جهازك وقف عشان التحديث، شغّله من جديد من اللعبة'); }
const PGE_WANT = new Map();   // install key -> {v, noAuto}: the version the game asked to switch to (it then closes with code 75)
let pmsGameQ = Promise.resolve();
function pgeEvent(id, g, l) {
  if (l === 'ready') { if (splashKey === id) closeSplash(); blackDone(id, 250); return; }
  if (l === 'quit') { blackIn('exit:' + id, 8000, { inMs: 600 }); return; }   // leaving the game: the screen fades to black, the game closes under it
  let m = /^trophy ([A-Za-z0-9_-]{1,40})$/.exec(l); if (m) { grantTrophy(g.game || id, m[1]); return; }
  m = /^version ([0-9][0-9.\-]{2,19})( noauto)?$/.exec(l); if (m) { PGE_WANT.set(id, { v: m[1], noAuto: !!m[2] }); return; }
  // PMS from inside a Premium Engine game: «pms add a,b» downloads those parts while it plays, «pms remove a» takes one away (one after another)
  m = /^pms (add|remove) ([a-z0-9-]{1,32}(?:,[a-z0-9-]{1,32}){0,15})$/.exec(l); if (m) { const ids = m[2].split(','), add = m[1] === 'add';
    pmsGameQ = pmsGameQ.then(async () => { const r = await pmsPick(id).catch(() => null); if (!r) return; const cur = Object.keys(pmsHave(id)).filter(k => !(pmsLater.get(id) || new Set()).has(k));
      const want = add ? [...new Set([...cur, ...ids])] : cur.filter(k => !ids.includes(k)); flash('PMS: ' + (add ? 'يتحمّل ' : 'ينحذف ') + ids.map(i => (r.mods.find(x => x.id === i) || {}).name || i).join('، '));
      try { await pmsApply(id, want); } catch (e) { pmsProgress(id, { id: ids[0], state: 'error', error: String(e && e.message || e).slice(0, 200) }); } }).catch(() => {}); return; }
  m = /^autoupdate ([01])$/.exec(l); if (m) { const reg = readReg(); if (reg[id]) { reg[id].noAuto = m[1] === '0' || undefined; writeReg(reg).catch(() => {}); } }
  m = /^icon (.{1,600})$/.exec(l); if (m) gameIconSet(id, g, m[1].trim()); }
// the game's own icon (its developers drew it in the game): the desktop shortcut and the library tile use it instead of the built-in one
const ICONS = path.join(app.getPath('userData'), 'icons');
const iconGid = (id, g) => g.game || plainKey(id).split('--')[0];
function pngToIco(png) { const h = Buffer.alloc(22); h.writeUInt16LE(0, 0); h.writeUInt16LE(1, 2); h.writeUInt16LE(1, 4); h.writeUInt8(0, 6); h.writeUInt8(0, 7); h.writeUInt8(0, 8); h.writeUInt8(0, 9); h.writeUInt16LE(1, 10); h.writeUInt16LE(32, 12); h.writeUInt32LE(png.length, 14); h.writeUInt32LE(22, 18); return Buffer.concat([h, png]); }
function gameIconSet(id, g, file) {
  const gid = iconGid(id, g); if (!validId(gid)) return; const png = path.join(ICONS, gid + '.png');
  const olds = () => { try { return fs.readdirSync(ICONS).filter(f => f.startsWith(gid + '-') && f.endsWith('.ico')); } catch (e) { return []; } };
  try {
    if (file === 'none') { if (!fs.existsSync(png)) return; fs.rmSync(png, { force: true }); for (const f of olds()) fs.rmSync(path.join(ICONS, f), { force: true }); }
    else { const b = fs.readFileSync(file); if (b.length > 2e6 || b.readUInt32BE(0) !== 0x89504e47) return; let same = false; try { same = fs.readFileSync(png).equals(b); } catch (e) {} if (same && olds().length) return;
      fs.mkdirSync(ICONS, { recursive: true }); for (const f of olds()) fs.rmSync(path.join(ICONS, f), { force: true });
      // a new file name every time: Windows keeps shortcut icons by file name, so the desktop shows the new one at once
      fs.writeFileSync(png, b); fs.writeFileSync(path.join(ICONS, gid + '-' + require('crypto').createHash('sha1').update(b).digest('hex').slice(0, 10) + '.ico'), pngToIco(b)); }
  } catch (e) { return; }
  const reg = readReg(); for (const [k, v] of Object.entries(reg)) if (iconGid(k, v) === gid && !isCon(k)) { removeShortcuts(v); makeShortcuts(k, v); }
  send('ps:icons-changed', {}); }
const gameIconFile = (id, g) => { const gid = iconGid(id, g); try { const f = fs.readdirSync(ICONS).find(f => f.startsWith(gid + '-') && f.endsWith('.ico')); return f ? path.join(ICONS, f) : null; } catch (e) { return null; } };
// the games' bridge: a Premium Engine game (BLOCK I C++) asks Premium Games for what needs the account (جزر المبدعين أونلاين).
// Only on this computer (127.0.0.1), with a secret given to the game when it starts; the account's token never leaves this app.
const BR = { port: 0, secret: crypto.randomBytes(18).toString('hex') };
const BR_KIND = 'blocki-cpp-isl', BR_MOD = 'blocki-cpp-mod', BR_PART = 700000;   // the workshop's kinds: islands, the players' mods
const brDoc = p => `${FB_DB}/${p}`;
async function brApi(method, p, body) {
  const t = await fbToken(); if (!t) throw new Error('signin');
  const r = await net.fetch(p.startsWith('http') ? p : `https://firestore.googleapis.com/v1/${FB_DB}/${p}`, { method, headers: { authorization: 'Bearer ' + t, 'content-type': 'application/json' }, body: body ? JSON.stringify(body) : undefined });
  if (r.status === 404) return null; const j = await r.json().catch(() => ({})); if (!r.ok) throw new Error((j.error && j.error.message) || String(r.status)); return j; }
const brS = f => f && (f.stringValue ?? (f.integerValue !== undefined ? +f.integerValue : f.timestampValue));
const brCard = d => { const f = d.fields || {}; return { id: d.name.split('/').pop(), title: brS(f.title) || '', desc: brS(f.desc) || '', mode: brS(f.mode) || 'c', author: brS(f.author) || '', authorName: brS(f.authorName) || '', plays: +brS(f.subs) || 0, size: +brS(f.size) || 0, at: Date.parse(brS(f.at) || '') || 0 }; };
const BRIDGE = {
  async me() { return { uid: (currentUser && currentUser.uid) || '', name: (currentUser && (currentUser.username || currentUser.name)) || '' }; },
  async list(kind) { const j = await brApi('POST', `https://firestore.googleapis.com/v1/${FB_DB}:runQuery`, { structuredQuery: { from: [{ collectionId: 'workshop' }], where: { fieldFilter: { field: { fieldPath: 'game' }, op: 'EQUAL', value: { stringValue: kind === 'mod' ? BR_MOD : BR_KIND } } }, limit: 300 } });
    const out = (j || []).filter(r => r.document).map(r => brCard(r.document)); out.sort((a, b) => b.plays - a.plays || b.at - a.at); return out; },
  async get(id) { if (!/^[A-Za-z0-9_-]{4,60}$/.test(id)) throw new Error('gone'); const d = await brApi('GET', `workshop/${id}`); if (!d) throw new Error('gone'); const n = +brS(d.fields.parts) || 0; let b64 = '';
    for (let i = 0; i < n; i++) { const q = await brApi('GET', `workshop/${id}/parts/${i}`); if (!q) throw new Error('incomplete'); b64 += brS(q.fields.d); }
    brApi('POST', `https://firestore.googleapis.com/v1/${FB_DB}:commit`, { writes: [{ transform: { document: brDoc(`workshop/${id}`), fieldTransforms: [{ fieldPath: 'subs', increment: { integerValue: '1' } }] } }] }).catch(() => {});
    return zlib.gunzipSync(Buffer.from(b64, 'base64')).toString('utf8'); },
  async remove(id) { if (!/^[A-Za-z0-9_-]{4,60}$/.test(id)) return true; const d = await brApi('GET', `workshop/${id}`); if (!d) return true; const n = +brS(d.fields.parts) || 0;
    const writes = []; for (let i = 0; i < n; i++) writes.push({ delete: brDoc(`workshop/${id}/parts/${i}`) });
    if (writes.length) await brApi('POST', `https://firestore.googleapis.com/v1/${FB_DB}:commit`, { writes }); await brApi('POST', `https://firestore.googleapis.com/v1/${FB_DB}:commit`, { writes: [{ delete: brDoc(`workshop/${id}`) }] }); return true; },
  async publish(meta, text, old) { const me = await BRIDGE.me(); if (!me.uid) throw new Error('signin');
    const b64 = zlib.gzipSync(Buffer.from(text, 'utf8'), { level: 9 }).toString('base64'); const parts = []; for (let i = 0; i < b64.length; i += BR_PART) parts.push(b64.slice(i, i + BR_PART)); if (parts.length > 12) throw new Error('big');
    const id = 'bci' + Date.now().toString(36) + crypto.randomBytes(4).toString('hex');
    const writes = [{ update: { name: brDoc(`workshop/${id}`), fields: { game: { stringValue: meta && meta.kind === 'mod' ? BR_MOD : BR_KIND }, author: { stringValue: me.uid }, authorName: { stringValue: String(me.name || 'لاعب').slice(0, 20) },
      title: { stringValue: String(meta.title || '').slice(0, 60) }, desc: { stringValue: String(meta.desc || '').slice(0, 600) }, mode: { stringValue: meta.mode === 's' ? 's' : 'c' },
      parts: { integerValue: String(parts.length) }, size: { integerValue: String(text.length) }, subs: { integerValue: '0' } } }, currentDocument: { exists: false }, updateTransforms: [{ fieldPath: 'at', setToServerValue: 'REQUEST_TIME' }] }];
    parts.forEach((d, i) => writes.push({ update: { name: brDoc(`workshop/${id}/parts/${i}`), fields: { d: { stringValue: d } } } }));
    await brApi('POST', `https://firestore.googleapis.com/v1/${FB_DB}:commit`, { writes }); if (old) await BRIDGE.remove(old).catch(() => {}); return id; },
  // «النسخة الأساسية» of BLOCK I C++: the developers' edits as one pack (bfOfficial/blocki + its parts blocki_r<rev>_<i>); everyone reads it, publishers write it
  // the developers' library of BLOCK I C++ (bciDevProjects): a project is one of a developer's edit files; kept in the cloud, shared with developers by name, or public
  libCard(d, full) { const f = d.fields || {}, arr = k => ((f[k] && f[k].arrayValue && f[k].arrayValue.values) || []).map(v => String(v.stringValue || ''));
    const o = { id: d.name.split('/').pop(), name: brS(f.name) || '', desc: brS(f.desc) || '', path: brS(f.path) || '', ownerId: brS(f.ownerId) || '', memberIds: arr('memberIds'), memberNames: arr('memberNames'),
      public: !!(f.public && f.public.booleanValue), rev: +brS(f.rev) || 0, ver: brS(f.ver) || '', game: brS(f.game) || '', updateTime: d.updateTime || '' };
    if (full) o.text = f.data && f.data.stringValue ? zlib.gunzipSync(Buffer.from(f.data.stringValue, 'base64')).toString('utf8') : ''; return o; },
  async libQuery(filter) { const j = await brApi('POST', `https://firestore.googleapis.com/v1/${FB_DB}:runQuery`, { structuredQuery: { from: [{ collectionId: 'bciDevProjects' }], where: { fieldFilter: filter }, limit: 300 } });
    return (j || []).filter(r => r.document).map(r => BRIDGE.libCard(r.document, false)).filter(c => c.game === 'blocki'); },
  async libMine() { const me = await BRIDGE.me(); if (!me.uid) throw new Error('signin'); return { uid: me.uid, list: await BRIDGE.libQuery({ field: { fieldPath: 'memberIds' }, op: 'ARRAY_CONTAINS', value: { stringValue: me.uid } }) }; },
  async libPublic() { return BRIDGE.libQuery({ field: { fieldPath: 'public' }, op: 'EQUAL', value: { booleanValue: true } }); },
  async libGet(id) { if (!/^[A-Za-z0-9_-]{4,60}$/.test(id)) throw new Error('gone'); const d = await brApi('GET', `bciDevProjects/${id}`); if (!d) throw new Error('gone'); return BRIDGE.libCard(d, true); },
  libFields(o) { const S = v => ({ stringValue: String(v) }), A = a => ({ arrayValue: { values: a.map(S) } });
    const f = { game: S('blocki'), name: S(String(o.name || '').slice(0, 60)), desc: S(String(o.desc || '').slice(0, 500)), path: S(String(o.path || '').slice(0, 120)), ownerId: S(o.ownerId), memberIds: A(o.memberIds), memberNames: A(o.memberNames),
      public: { booleanValue: !!o.public }, rev: { integerValue: String(o.rev || 0) }, ver: S(o.ver || '') }; if (o.data != null) f.data = S(o.data); return f; },
  async libWrite(id, o, updateTime) { const w = { update: { name: brDoc(`bciDevProjects/${id}`), fields: BRIDGE.libFields(o) } }; w.currentDocument = updateTime ? { updateTime } : { exists: false };
    await brApi('POST', `https://firestore.googleapis.com/v1/${FB_DB}:commit`, { writes: [w] }); },
  async libSave(meta, text) { const me = await BRIDGE.me(); if (!me.uid) throw new Error('signin'); const data = zlib.gzipSync(Buffer.from(text, 'utf8'), { level: 9 }).toString('base64'); if (data.length > 890000) throw new Error('big');
    if (meta.id) { const d = await brApi('GET', `bciDevProjects/${meta.id}`);
      if (d) { const c = BRIDGE.libCard(d, false); if (!meta.force && +meta.rev !== c.rev) throw new Error('CONFLICT');
        await BRIDGE.libWrite(c.id, Object.assign(c, { name: meta.name || c.name, desc: meta.desc != null ? meta.desc : c.desc, data, rev: c.rev + 1, ver: meta.ver }), d.updateTime); return { id: c.id, rev: c.rev + 1 }; } }
    const id = 'bcp' + Date.now().toString(36) + crypto.randomBytes(4).toString('hex');
    await BRIDGE.libWrite(id, { name: meta.name, desc: meta.desc || '', path: meta.path, ownerId: me.uid, memberIds: [me.uid], memberNames: [String(me.name || 'مطور').slice(0, 30)], public: false, rev: 1, ver: meta.ver, data }); return { id, rev: 1 }; },
  async libChange(id, fn) { const d = await brApi('GET', `bciDevProjects/${id}`); if (!d) throw new Error('gone'); const c = BRIDGE.libCard(d, false); fn(c); await BRIDGE.libWrite(id, c, d.updateTime); return c; },
  async libSetPublic(id, on) { return BRIDGE.libChange(id, c => { c.public = !!on; }); },
  async libAdd(id, un) { const name = String(un || '').trim().toLowerCase(); if (!/^[a-z0-9_.-]{2,30}$/.test(name)) throw new Error('nouser'); const u = await brApi('GET', `usernames/${name}`); const uid = u && brS(u.fields.uid); if (!uid) throw new Error('nouser');
    return BRIDGE.libChange(id, c => { if (c.memberIds.includes(uid)) return; if (c.memberIds.length >= 20) throw new Error('full'); c.memberIds.push(uid); c.memberNames.push(name); }); },
  async libRemove(id, uid) { return BRIDGE.libChange(id, c => { const i = c.memberIds.indexOf(uid); if (i < 0 || uid === c.ownerId) return; c.memberIds.splice(i, 1); c.memberNames.splice(i, 1); }); },
  async libDel(id) { await brApi('POST', `https://firestore.googleapis.com/v1/${FB_DB}:commit`, { writes: [{ delete: brDoc(`bciDevProjects/${id}`) }] }); return true; },
  async offInfo() { const d = await brApi('GET', 'bfOfficial/blocki'); if (!d) return null; const f = d.fields || {};
    const hist = ((f.hist && f.hist.arrayValue && f.hist.arrayValue.values) || []).map(v => String(v.stringValue || '')).filter(Boolean);
    return { rev: +brS(f.rev) || 0, parts: +brS(f.parts) || 0, ver: brS(f.ver) || '', seq: +brS(f.seq) || 0, top: +brS(f.top) || 0, by: brS(f.by) || '', at: brS(f.at) || '', note: brS(f.note) || '', size: +brS(f.size) || 0, hist }; },
  async offGet(haveSeq) { const info = await BRIDGE.offInfo(); if (!info || !info.rev) return { rev: 0 }; if (+haveSeq === info.seq) return Object.assign(info, { same: true });
    let b64 = ''; for (let i = 0; i < info.parts; i++) { const q = await brApi('GET', `bfOfficial/blocki_r${info.rev}_${i}`); if (!q) throw new Error('incomplete'); b64 += brS(q.fields.data); }
    return Object.assign(info, { text: zlib.gunzipSync(Buffer.from(b64, 'base64')).toString('utf8') }); },
  async offPointer(info, rev, parts, ver, note, size, hist) { const me = await BRIDGE.me(); if (!me.uid) throw new Error('signin');
    return { update: { name: brDoc('bfOfficial/blocki'), fields: { rev: { integerValue: String(rev) }, parts: { integerValue: String(parts) }, ver: { stringValue: String(ver || '') }, seq: { integerValue: String(((info && info.seq) || 0) + 1) },
      top: { integerValue: String(Math.max(rev, (info && info.top) || 0)) }, hist: { arrayValue: { values: hist.slice(-40).map(h => ({ stringValue: h })) } }, by: { stringValue: String(me.name || 'مطور').slice(0, 30) }, byId: { stringValue: me.uid },
      note: { stringValue: String(note || '').slice(0, 200) }, size: { integerValue: String(size || 0) } } }, updateTransforms: [{ fieldPath: 'at', setToServerValue: 'REQUEST_TIME' }] }; },
  async offPublish(meta, text) { const me = await BRIDGE.me(); if (!me.uid) throw new Error('signin'); const info = await BRIDGE.offInfo();
    const b64 = zlib.gzipSync(Buffer.from(text, 'utf8'), { level: 9 }).toString('base64'); const parts = []; for (let i = 0; i < b64.length; i += 690000) parts.push(b64.slice(i, i + 690000)); if (parts.length > 100) throw new Error('big');
    const rev = ((info && info.top) || 0) + 1, note = String(meta.note || '').replace(/\|/g, '/').slice(0, 200), ver = String(meta.ver || '');
    const hist = ((info && info.hist) || []).concat([[rev, parts.length, ver, String(me.name || 'مطور').replace(/\|/g, '/').slice(0, 30), Date.now(), note].join('|')]);
    const writes = parts.map((d, i) => ({ update: { name: brDoc(`bfOfficial/blocki_r${rev}_${i}`), fields: { data: { stringValue: d }, rev: { integerValue: String(rev) }, i: { integerValue: String(i) } } } }));
    writes.push(await BRIDGE.offPointer(info, rev, parts.length, ver, note, text.length, hist));
    await brApi('POST', `https://firestore.googleapis.com/v1/${FB_DB}:commit`, { writes }); return BRIDGE.offInfo(); },
  async offRestore(rev) { const info = await BRIDGE.offInfo(); if (!info) throw new Error('gone'); const h = info.hist.find(x => +x.split('|')[0] === +rev); if (!h) throw new Error('gone'); const [r, parts, ver] = h.split('|');
    const hist = info.hist.concat([[+r, +parts, ver, '', Date.now(), 'رجوع لنسخة ' + r].join('|')]);
    await brApi('POST', `https://firestore.googleapis.com/v1/${FB_DB}:commit`, { writes: [await BRIDGE.offPointer(info, +r, +parts, ver, 'رجوع لنسخة ' + r, info.size, hist)] }); return BRIDGE.offInfo(); } };
app.whenReady().then(() => {
  const srv = require('http').createServer((req, res) => {
    const u = new URL(req.url, 'http://127.0.0.1'); const seg = u.pathname.split('/').filter(Boolean);
    const send = (code, body, type) => { res.writeHead(code, { 'content-type': type || 'application/json; charset=utf-8' }); res.end(body); };
    if (seg[0] !== BR.secret || req.socket.remoteAddress && !/^(::ffff:)?127\.0\.0\.1$|^::1$/.test(req.socket.remoteAddress)) return send(403, '{"err":"no"}');
    let body = ''; req.setEncoding('utf8'); req.on('data', c => { body += c; if (body.length > 12e6) req.destroy(); });
    req.on('end', async () => {
      try { const op = seg.slice(1).join('/'), id = u.searchParams.get('id') || '';
        if (op === 'me') return send(200, JSON.stringify(await BRIDGE.me()));
        if (op === 'isl/list') return send(200, JSON.stringify(await BRIDGE.list(u.searchParams.get('kind') || '')));
        if (op === 'isl/get') return send(200, await BRIDGE.get(id), 'text/plain; charset=utf-8');
        if (op === 'isl/remove') { await BRIDGE.remove(id); return send(200, '{"ok":true}'); }
        if (op === 'lib/mine') return send(200, JSON.stringify(await BRIDGE.libMine()));
        if (op === 'lib/public') return send(200, JSON.stringify(await BRIDGE.libPublic()));
        if (op === 'lib/get') return send(200, JSON.stringify(await BRIDGE.libGet(id)));
        if (op === 'lib/save') { const nl = body.indexOf('\n'); return send(200, JSON.stringify(await BRIDGE.libSave(JSON.parse(body.slice(0, nl)), body.slice(nl + 1)))); }
        if (op === 'lib/setpublic') return send(200, JSON.stringify(await BRIDGE.libSetPublic(id, u.searchParams.get('on') === '1')));
        if (op === 'lib/add') return send(200, JSON.stringify(await BRIDGE.libAdd(id, u.searchParams.get('un') || '')));
        if (op === 'lib/remove') return send(200, JSON.stringify(await BRIDGE.libRemove(id, u.searchParams.get('uid') || '')));
        if (op === 'lib/del') return send(200, JSON.stringify(await BRIDGE.libDel(id)));
        if (op === 'off/get') return send(200, JSON.stringify(await BRIDGE.offGet(u.searchParams.get('seq') || '')));
        if (op === 'off/publish') { const nl = body.indexOf('\n'); return send(200, JSON.stringify(await BRIDGE.offPublish(JSON.parse(body.slice(0, nl)), body.slice(nl + 1)))); }
        if (op === 'off/restore') return send(200, JSON.stringify(await BRIDGE.offRestore(u.searchParams.get('rev') || '')));
        if (op === 'isl/publish') { const nl = body.indexOf('\n'); const meta = JSON.parse(body.slice(0, nl)); return send(200, JSON.stringify({ id: await BRIDGE.publish(meta, body.slice(nl + 1), u.searchParams.get('old') || '') })); }
        send(404, '{"err":"op"}');
      } catch (e) { send(500, JSON.stringify({ err: String(e && e.message || e) })); } }); });
  srv.listen(0, '127.0.0.1', () => { BR.port = srv.address().port; }); srv.on('error', () => {}); });
const PGE_EVENTS = id => path.join(app.getPath('userData'), 'events', id + '.txt');
function launchPge(id, g) {
  const old = pgeProcs.get(id); if (old && old.exitCode === null || pgeAdopted.has(id)) { focusGame(id); if (splashKey === id) closeSplash(); return; }
  const dir = gameDir(id, g), ev = PGE_EVENTS(id);
  writePgeAccount(g.game || plainKey(id));
  try { fs.mkdirSync(path.dirname(ev), { recursive: true }); fs.writeFileSync(ev, ''); } catch (e) {}
  const cm = isCon(id);   // the console's install is the game's console version (controller menus, lighter graphics)
  const exe = path.join(dir, g.entry);
  const child = require('child_process').spawn(exe, [], { cwd: path.dirname(exe), stdio: 'ignore', windowsHide: false, detached: true,   // its own program: it stays open while Premium Games restarts for its update
    env: { ...process.env, ...(PGE_ACCOUNT[g.game || plainKey(id)] ? { PW_DATA: SAVES_OF(PGE_ACCOUNT[g.game || plainKey(id)]) } : {}), PREMIUM_GAMES: '1', PREMIUM_EDITION: g.edition || (String(id).split('--')[1] || ''), PREMIUM_CONSOLE: cm ? '1' : '0', PREMIUM_GAMES_EVENTS: ev, PREMIUM_GAMES_USER: playerName() || '', PREMIUM_GAMES_BRIDGE: BR.port ? `127.0.0.1:${BR.port}/${BR.secret}` : '', PREMIUM_GAMES_VERSION: g.version || '', PREMIUM_GAMES_AUTOUPDATE: g.noAuto ? '0' : '1' } });
  pgeProcs.set(id, child);
  let read = 0;
  const poll = setInterval(() => {   // trophies the game wrote
    try { const b = fs.readFileSync(ev, 'utf8'); if (b.length <= read) return; const lines = b.slice(read).split('\n'); read = b.length - lines[lines.length - 1].length;
      for (const l of lines.slice(0, -1)) pgeEvent(id, g, l.trim()); } catch (e) {}
  }, 250);
  child.on('error', e => { child.spawnError = String(e && e.message || e); });
  child.on('exit', code => { clearInterval(poll); if (pgeProcs.get(id) === child) pgeProcs.delete(id); blackDone(id); blackDone('exit:' + id, 350, 900);
    try { const b = fs.readFileSync(ev, 'utf8').slice(read); for (const l of b.split('\n')) pgeEvent(id, g, l.trim()); } catch (e) {}
    // 75 = the game asked to start again (e.g. switching to developer mode): it is started again from here so it stays tracked
    if (code === 75) { const want = PGE_WANT.get(id); PGE_WANT.delete(id);
      setTimeout(async () => { try { if (want) { await install(id, { version: want.v, noAuto: want.noAuto }); } launchPge(id, readReg()[id] || g); } catch (e) { flash('ما قدرت أغيّر الإصدار: ' + (e.message || e)); try { launchPge(id, readReg()[id] || g); } catch (er) { markStopped(id); } } }, 300); return; }
    markStopped(id); });
  if (cm) { const game = g.game || id; csLog('game-start', { game, key: id, version: g.version || '', from: 'console' }); csGame(game, r => ({ sessions: r.sessions + 1, last: Date.now(), version: g.version || r.version })); }
  setTimeout(() => { if (splashKey === id && !blackWin) closeSplash(); }, 2500);
  gameKeys(true);
  markRunning(id);
}
// a window of another program to the front (Windows lets only the program in front do that: PremiumPad does it)
function focusPid(pid) {
  if (process.platform !== 'win32' || !pid) return;
  if (padProc) { try { padProc.stdin.write('focus ' + pid + '\n'); } catch (e) {} return; }
  if (fs.existsSync(PAD_EXE())) { try { require('child_process').spawn(PAD_EXE(), ['--focus', String(pid)], { stdio: 'ignore', windowsHide: true, detached: true }).unref(); } catch (e) {} }
}

// Installs from before editions were separate: give them their game id and an edition in the name and shortcut
function migrateReg() {
  try {
    const reg = readReg(); let changed = false;
    for (const [k, v] of Object.entries(reg)) {
      if (v.type === 'bf-launcher' || isCon(k)) continue;
      const base = v.base || (v.game ? String(v.name).replace(/ (Demo|Standard|Gold)$/, '') : v.name);
      const want = edTitle(base, v.edition);
      if (v.game && v.base && v.name === want) continue;
      removeShortcuts(v);
      v.game = v.game || k.split('--')[0]; v.base = base; v.name = want; changed = true;
      makeShortcuts(k, v);
    }
    if (changed) writeReg(reg).catch(() => {});
  } catch (e) {}
}
// Older versions installed BLOCKFALL once per edition ("BLOCK I Gold", "… Demo"…): merge them into one
// "BLOCK I" install with one icon. The launcher keeps the player's edition choice, so our old license.json goes.
function migrateBf() {
  try {
    const reg = readReg(), old = Object.entries(reg).filter(([k, v]) => v.type === 'bf-launcher' && !BFV[k]);
    for (const [k, v] of old) { removeShortcuts(v); delete reg[k]; }
    if (old.length && !reg.blockfall && fs.existsSync(BF_EXE)) {
      const v = old.map(x => x[1]).sort((a, b) => (b.lastPlayed || 0) - (a.lastPlayed || 0))[0];
      reg.blockfall = { ...v, game: 'blockfall', base: BFV.blockfall.name, name: BFV.blockfall.name, edition: undefined, unlock: undefined, entry: BFV.blockfall.exe, icon: 'resources/app/icon.ico' };
    }
    for (const [k, v] of Object.entries(reg)) if (v.type === 'bf-launcher' && (v.name !== BFV[k].name || v.edition)) { removeShortcuts(v); v.name = v.base = BFV[k].name; delete v.edition; delete v.unlock; }
    try { const f = path.join(BF_DATA, 'license.json'); const L = JSON.parse(fs.readFileSync(f, 'utf8')); if (L.ps) fs.rmSync(f, { force: true }); } catch (e) {}
    if (old.length || Object.values(reg).some(v => v.type === 'bf-launcher')) writeRegSync(reg);
    for (const k of Object.keys(BFV)) if (reg[k]) makeShortcuts(k, reg[k]);
  } catch (e) {}
}
/* BLOCKFALL's launcher program: Premium Games brings its app files up to date before starting it
   (the same files the launcher would fetch for itself), so an older launcher never runs. */
const vnum = v => String(v || '0').split('.').map(n => +n || 0);
const vgt = (a, b) => { const x = vnum(a), y = vnum(b); for (let i = 0; i < Math.max(x.length, y.length); i++) { if ((x[i] || 0) !== (y[i] || 0)) return (x[i] || 0) > (y[i] || 0); } return false; };
async function bfAppUpdate(m, game) {
  try {
    const site = (m && m.site) || 'https://abdullra7manx-cmyk.github.io/terravolt/', dir = path.join(bfv(game || 'blockfall').dir, 'resources', 'app');
    if (!fs.existsSync(dir)) return;
    const L = await fetchJSON(new URL('launcher/launcher.json', site).href), A = L && L.app; if (!A || !A.files) return;
    let cur = '0'; try { cur = JSON.parse(fs.readFileSync(path.join(dir, 'package.json'), 'utf8')).version; } catch (e) {}
    if (!vgt(A.version, cur)) return;
    const bufs = [];
    for (const f of A.files) { const r = await net.fetch(new URL(f.url, site).href); if (!r.ok) throw new Error('download ' + f.path);
      const b = Buffer.from(await r.arrayBuffer()); if (crypto.createHash('sha1').update(b).digest('hex') !== f.sha1) throw new Error('sha1 ' + f.path); bufs.push([f.path, b]); }
    for (const [p, b] of bufs) { const dest = path.join(dir, p); if (!dest.startsWith(dir)) continue; fs.writeFileSync(dest + '.new', b); fs.renameSync(dest + '.new', dest); }
    try { const pj = path.join(dir, 'package.json'), j = JSON.parse(fs.readFileSync(pj, 'utf8')); j.version = A.version; fs.writeFileSync(pj, JSON.stringify(j, null, 2)); } catch (e) {}
  } catch (e) { /* offline: the launcher updates itself next time */ }
}
// The launcher's own icons (from installs made before Premium Games managed it) open the launcher directly:
// ours (same name) replace them, so the game always starts through Premium Games, like Steam.
function fixBfShortcuts() {
  const own = Object.entries(installedNow()).filter(([k, v]) => v.type === 'bf-launcher' && !isCon(k));
  const menu = path.join(app.getPath('appData'), 'Microsoft', 'Windows', 'Start Menu', 'Programs');
  for (const [k, v] of own) {
    for (const p of [path.join(menu, v.name + '.lnk'), path.join(app.getPath('desktop'), v.name + '.lnk')]) {
      try { if (fs.existsSync(p) && shell.readShortcutLink(p).target !== process.execPath) fs.rmSync(p, { force: true }); } catch (e) {} }
    makeShortcuts(k, v);
  }
}

/* ---------------- install / uninstall ---------------- */
const busy = new Set();
function send(ch, payload) { if (mainWin && !mainWin.isDestroyed()) mainWin.webContents.send(ch, payload); }
// a download's progress, shown by the system it belongs to (the page sees the plain key)
const progNow = new Map();
function sendProg(p) { const k = p.id; if (p.phase === 'done' || p.phase === 'error') progNow.delete(k); else progNow.set(k, p);
  if (isCon(k) === consoleOn) send('ps:progress', { ...p, id: plainKey(k) }); watchPushSoon(); }

// every request gives up instead of waiting for ever: a connection that died (the computer slept, the Wi-Fi changed) used to
// leave the update check waiting on it, and no update came until Premium Games was closed and opened again
async function fetchJSON(url) {
  const ac = new AbortController(), to = setTimeout(() => ac.abort(), 20000); let r;
  try { r = await net.fetch(url + (url.includes('?') ? '&' : '?') + 't=' + Date.now(), { cache: 'no-store', signal: ac.signal }); } finally { clearTimeout(to); }
  if (!r.ok) throw new Error('HTTP ' + r.status + ' · ' + url);
  return r.json();
}
// (the end-to-end test can hand in the games list of the branch it tests)
// the store's games (games.json) and the games made with Premium Engine and published from it (Premium Cloud's catalog.json)
const fetchManifest = async () => {
  if (global.__psManifestFile) return JSON.parse(fs.readFileSync(global.__psManifestFile, 'utf8'));
  const m = await fetchJSON(SITE + 'games.json'); m.games = m.games || {};
  try { const c = await fetchJSON(SITE + 'catalog.json');
    for (const x of (c && c.games) || []) if (x && /^[a-z0-9][a-z0-9-]{2,39}$/.test(x.id || '') && !m.games[x.id] && /^https:\/\//.test(x.dist || ''))
      m.games[x.id] = { type: 'pge', name: x.titleEn || x.title, dist: x.dist, installSize: x.size || 0, free: !!x.free, achievements: {} }; } catch (e) {}
  return m; };

// Puts a freshly unpacked folder in place of the installed one. Windows may still hold files of a game that just closed
// (the old copy is moved aside, with retries): if the new copy can't go in, the old one goes back, so a failed update
// never leaves the game missing.
async function swapDir(from, to) {
  const retry = async f => { for (let i = 0; ; i++) { try { return await f(); } catch (e) { if (i >= 20 || !['EPERM', 'EBUSY', 'EACCES', 'ENOTEMPTY'].includes(e.code)) throw e; await new Promise(r => setTimeout(r, 250 + i * 150)); } } };
  const aside = to + '.old';
  await fsp.mkdir(path.dirname(to), { recursive: true });
  await fsp.rm(aside, { recursive: true, force: true }).catch(() => {});
  const had = fs.existsSync(to);
  if (had) await retry(() => fsp.rename(to, aside));
  try { await retry(() => fsp.rename(from, to)); }
  catch (e) { if (had) await retry(() => fsp.rename(aside, to)).catch(() => {}); throw e; }
  if (had) fsp.rm(aside, { recursive: true, force: true }).catch(() => {});
}
// "00.01.02" > "00.01.01": an update is only a newer version (a stale copy of the update file never reinstalls an older one)
const newerVersion = (a, b) => { const p = v => String(v || '').split(/[.\-]/).map(x => parseInt(x, 10) || 0); const x = p(a), y = p(b);
  for (let i = 0; i < Math.max(x.length, y.length); i++) { if ((x[i] || 0) !== (y[i] || 0)) return (x[i] || 0) > (y[i] || 0); } return false; };
// Latest version each game's own update source offers right now.
async function latestOf(m) {
  if (m.type === 'bf-launcher') { const p = await fetchJSON(m.parts); let game = ''; try { game = (await fetchJSON(m.gameManifest)).latest.release; } catch (e) {} return { version: p.version, game, size: p.size }; }
  if (m.type === 'manifest') { const j = await fetchJSON(m.base + 'manifest.json'); return { version: j.version, files: j.files }; }
  if (m.type === 'pge') { const j = await fetchJSON(m.dist + 'version.json'); return { version: j.version, size: (+j.size || 0) + (j.console ? +j.console.size || 0 : 0) }; }
  return { version: m.version };
}
// Like Steam: an update of any installed game starts downloading by itself as soon as it's out (checked when the app starts and
// every few minutes, and again when a game closes); it shows in Downloads while it downloads. A game that's running updates
// when it closes. BLOCKFALL's own launcher program updates itself (and is brought up to date here too).
let autoUpdBusy = false, autoUpdAt = 0, autoRetry = null, autoAgain = false;
async function autoUpdateGames() {
  // a check asked for while one runs (e.g. a game just closed) runs right after it, instead of being dropped until the next round
  if (autoUpdBusy && Date.now() - autoUpdAt < 30 * 60000) { autoAgain = true; return; } autoUpdBusy = true; autoUpdAt = Date.now(); autoAgain = false; let failed = false;
  try {
    const man = await fetchManifest(), games = man.games || {}, inst = installedNow(), latest = {};
    for (const [id, g] of Object.entries(inst)) {
      if (busy.has(id)) continue;
      const m = games[g.game]; if (!m) continue;
      if (g.type === 'pge' && !running.has(id) && await exeRunning(g.entry, gameDir(id, g))) pgeAdopt(id, g.entry);
      if (running.has(id)) {   // running: a Premium Engine game's update downloads now and goes in when it closes
        if (g.type === 'pge') { try { const j = await fetchJSON(m.dist + 'version.json'); if (j.version && (!g.version || newerVersion(j.version, g.version))) await prepareUpdate(id, m, j); } catch (e) { failed = true; } }
        continue; }
      // a renamed game takes its new name (library, icons) without being installed again
      if ((g.type === 'bf-launcher' || g.type === 'pge') && m.name && g.name !== pubName(m.name)) { try { const reg = readReg(); if (reg[id]) { removeShortcuts(reg[id]); reg[id].name = reg[id].base = pubName(m.name); await writeReg(reg); makeShortcuts(id, reg[id]); send('ps:installed-changed', {}); updateTray(); } } catch (e) {} }
      try {
        if (g.type === 'bf-launcher') { await bfAppUpdate(m, g.game); continue; }
        if (g.type !== 'manifest' && g.type !== 'pge') continue;
        // updates are compulsory, like Steam: a version picked in the game / auto-updates turned off no longer hold it back
        const l = latest[g.game] || (latest[g.game] = await latestOf(m));
        if (l.version && (!g.version || newerVersion(l.version, g.version))) await install(id);
      } catch (e) { failed = true; }   // offline or a failed download: tried again shortly
    }
  } catch (e) { failed = true; } finally { autoUpdBusy = false; if (autoAgain) { autoAgain = false; setTimeout(autoUpdateGames, 500); } else if (failed) { clearTimeout(autoRetry); autoRetry = setTimeout(autoUpdateGames, 45000); } }
}
function startAutoUpdates() { setTimeout(autoUpdateGames, 15000); setInterval(autoUpdateGames, 3 * 60000);
  // and straight away when the computer wakes up, when the internet comes back, and when you come back to the window
  try { const { powerMonitor } = require('electron'); powerMonitor.on('resume', () => setTimeout(autoUpdateGames, 8000)); powerMonitor.on('unlock-screen', () => setTimeout(autoUpdateGames, 5000)); } catch (e) {}
  app.on('browser-window-focus', () => { if (Date.now() - autoUpdAt > 60000) autoUpdateGames(); }); }
async function getLatest() {
  const man = await fetchManifest(), out = {};
  await Promise.all(Object.entries(man.games || {}).map(async ([id, m]) => { try { const l = await latestOf(m); out[id] = { version: l.version, game: l.game || '' }; } catch (e) {} }));
  return out;
}

// Stream a URL to disk (or memory) with progress.
// download speed limit (Downloads → settings), 0 = no limit; bytes per second
const SETTINGS_FILE = () => path.join(app.getPath('userData'), 'settings.json');
const settings = () => { try { return JSON.parse(fs.readFileSync(SETTINGS_FILE(), 'utf8')); } catch (e) { return {}; } };
async function download(url, onBytes, toFile) {
  const limit = +settings().limit || 0, t0 = Date.now(); let got = 0;
  // no answer in 30 s, or nothing received for 60 s: stopped (the next check starts it again)
  const ac = new AbortController(); let idle = setTimeout(() => ac.abort(), 30000); const poke = () => { clearTimeout(idle); idle = setTimeout(() => ac.abort(), 60000); };
  try {
  const res = await net.fetch(url, { cache: 'no-store', signal: ac.signal }); poke();
  if (!res.ok || !res.body) throw new Error('فشل التحميل (' + res.status + ')');
  const reader = res.body.getReader(), parts = [];
  const out = toFile ? fs.createWriteStream(toFile) : null;
  for (;;) {
    const { done, value } = await reader.read();
    if (done) break;
    poke(); onBytes(value.length); got += value.length;
    if (limit > 0) { const ahead = got / limit * 1000 - (Date.now() - t0); if (ahead > 15) await new Promise(r => setTimeout(r, ahead)); }
    if (out) { if (!out.write(Buffer.from(value))) await new Promise(r => out.once('drain', r)); } else parts.push(Buffer.from(value));
  }
  if (out) { await new Promise((r, j) => out.end(err => err ? j(err) : r())); return null; }
  return Buffer.concat(parts);
  } finally { clearTimeout(idle); }
}

// A Premium Engine game's zip, downloaded, checked and unpacked into dir. Every version's zip has the same name on its CDN,
// which keeps a copy for minutes: the address carries the version's sha256, so a new version is never served the old zip
// (that made a fresh update fail as "arrived incomplete" until the CDN let go of the old file).
async function pgeFetch(m, pick, tick, tmpZip, dir) {
  const own = !(pick.url && /^https:\/\//.test(pick.url)), url = own ? m.dist + encodeURIComponent(pick.file) + '?v=' + pick.sha256.slice(0, 16) : pick.url;
  try {
    await download(url, tick, tmpZip);
    const h = crypto.createHash('sha256'); await new Promise((res, rej) => fs.createReadStream(tmpZip).on('data', d => h.update(d)).on('end', res).on('error', rej));
    if (h.digest('hex') !== pick.sha256) throw new Error('الملف وصل ناقص، جرّب مرة ثانية');
    const raw = dir + '.zip-out';
    await fsp.rm(raw, { recursive: true, force: true }); await fsp.rm(dir, { recursive: true, force: true });
    await require('extract-zip')(tmpZip, { dir: raw });
    const inner = path.join(raw, pick.zipRoot || '');
    if (!(inner + path.sep).startsWith(raw + path.sep) || !fs.existsSync(path.join(inner, pick.exe))) { await fsp.rm(raw, { recursive: true, force: true }); throw new Error('اللعبة ناقصة في الملف'); }
    await fsp.rename(inner, dir);
    await fsp.rm(raw, { recursive: true, force: true });
  } finally { await fsp.rm(tmpZip, { force: true }).catch(() => {}); } }
// Like Steam / Epic: an update that comes out while the game is running downloads and unpacks right away, next to the game
// (it can't replace files the game is using); the moment the game closes it goes in, in a second, no download then.
const PREP = new Map();
// Is a game's program running, whoever started it? Premium Games only knew the games it started itself: after it restarted
// (its own update) a game that was still open looked closed, its update tried to replace files the game was using, failed,
// and tried again for ever ("جاري فك الملفات" that never ends). Now the program is looked for by name.
// Its processes and whether each has a window: the game has one; a copy with none is one of its background servers or a game
// that closed its window but never ended (those held the files and the update failed for ever).
// only copies started from this game's own folder count (the console's copy of the same game is another program)
function exeProcs(image, dir) { return new Promise(res => { if (process.platform !== 'win32' || !image) return res([]);
  const name = path.basename(image).replace(/\.exe$/i, '').replace(/'/g, "''");
  require('child_process').execFile('powershell.exe', ['-NoProfile', '-NonInteractive', '-Command', `Get-Process -Name '${name}' -ErrorAction SilentlyContinue | ForEach-Object { "$($_.Id) $([int64]$_.MainWindowHandle) $($_.Path)" }`],
    { windowsHide: true, timeout: 15000 }, (e, out) => { const d = dir ? path.resolve(dir).toLowerCase() + path.sep : null;
      res(String(out || '').split(/\r?\n/).map(l => l.trim()).filter(Boolean).map(l => { const a = l.split(' '); return { pid: +a[0], win: +a[1] !== 0, path: a.slice(2).join(' ') }; })
        .filter(p => p.pid > 0 && (!d || !p.path || p.path.toLowerCase().startsWith(d)))); }); }); }
async function exeRunning(image, dir) { return (await exeProcs(image, dir)).some(p => p.win); }   // the game is open (a window)
const killPid = (pid, force) => new Promise(r => require('child_process').execFile('taskkill', force ? ['/F', '/PID', String(pid)] : ['/PID', String(pid)], { windowsHide: true }, () => r()));
// a game found running that Premium Games didn't start: it is counted as running (and its update waits) until it closes
const pgeAdopted = new Map();
function pgeAdopt(id, image) { if (pgeAdopted.has(id) || pgeProcs.has(id)) return; markRunning(id); const dir = gameDir(id, readReg()[id]);
  const t = setInterval(async () => { if (pgeProcs.has(id)) { clearInterval(t); pgeAdopted.delete(id); return; }
    if (!(await exeRunning(image, dir))) { clearInterval(t); pgeAdopted.delete(id); markStopped(id); } }, 5000);
  pgeAdopted.set(id, { t, image, dir }); }
const nextDir = id => gameDir(id) + '.next', nextMark = id => gameDir(id) + '.next.json';
async function pgeReady(id, pick) {
  try { const mk = JSON.parse(await fsp.readFile(nextMark(id), 'utf8'));
    if (mk.sha256 === pick.sha256 && fs.existsSync(path.join(nextDir(id), pick.exe))) { await fsp.rm(nextMark(id), { force: true }); return nextDir(id); } } catch (e) {}
  await fsp.rm(nextDir(id), { recursive: true, force: true }).catch(() => {}); await fsp.rm(nextMark(id), { force: true }).catch(() => {}); return null; }
function prepareUpdate(id, m, j) {
  if (PREP.has(id) || busy.has(id)) return PREP.get(id);
  const pick = isCon(id) && j.console ? j.console : j;
  const p = (async () => {
    try { const mk = JSON.parse(await fsp.readFile(nextMark(id), 'utf8')); if (mk.sha256 === pick.sha256 && fs.existsSync(path.join(nextDir(id), pick.exe))) return; } catch (e) {}
    let received = 0, last = 0; const total = +pick.size || 0, name = (readReg()[id] || {}).name || id;
    const tick = n => { received += n; const now = Date.now(); if (now - last > 150) { last = now; sendProg({ id, phase: 'download', received, total: total || received, waiting: true }); } };
    sendProg({ id, phase: 'download', received: 0, total, waiting: true });
    try {
      const tmp = nextDir(id) + '.tmp';
      await fsp.mkdir(path.dirname(tmp), { recursive: true });
      await pgeFetch(m, pick, tick, path.join(app.getPath('temp'), `ps-${id}-next-${Date.now()}.zip`), tmp);
      await fsp.rm(nextDir(id), { recursive: true, force: true }); await fsp.rename(tmp, nextDir(id));
      await fsp.writeFile(nextMark(id), JSON.stringify({ version: j.version, sha256: pick.sha256, at: Date.now() }));
      sendProg({ id, phase: 'clear' });
      flash(`تحديث ${name} ${j.version} نزل · يتثبت أول ما تقفل اللعبة`);
    } catch (e) { sendProg({ id, phase: 'clear' }); throw e; }
  })().finally(() => PREP.delete(id));
  PREP.set(id, p); return p; }
/* ---------------- PMS (PREMIUM Modular System) ----------------
   Like Halo MCC / Call of Duty HQ: a game made with Premium Engine can come in parts. Its version.json lists them
   ("pms": [{ id, name, desc, file, sha256, size, unpacked, default, required, url }]; the console version has its own in
   console.pms). The game itself installs as before; each part chosen goes into <game>\PMS\<id>\ (its files at their own
   places, checked with its sha256), and can be added or removed later without installing the game again. Updates bring
   the parts that are in. The game reads them (runtime: window.PMS) and opens this window with premiumstudio://pms/<key>/<part>.
   On the console the same window works with the controller. */
const pmsBad = x => !x || typeof x !== 'object' || !/^[a-z0-9-]{1,32}$/.test(x.id || '') || !x.file || /[\\/]|\.\./.test(x.file) || !/^[0-9a-f]{64}$/.test(x.sha256 || '') || (x.url && !/^https:\/\//.test(x.url));
const pmsOf = pick => (Array.isArray(pick && pick.pms) ? pick.pms : []).filter(x => !pmsBad(x));
// where the game reads its parts: the runtime looks in <its game folder>\PMS, and a Premium Engine game's files are in
// <install>\game (next to its program). Parts put next to the program by 0.0.66 and before are moved there once.
const pmsIn = dir => fs.existsSync(path.join(dir, 'game')) ? path.join(dir, 'game', 'PMS') : path.join(dir, 'PMS');
function pmsDir(key) { const d = gameDir(key), want = pmsIn(d), old = path.join(d, 'PMS');
  if (want !== old && fs.existsSync(old)) { try {
    if (!fs.existsSync(want)) fs.renameSync(old, want);
    else { for (const n of fs.readdirSync(old)) { const t = path.join(want, n); if (!fs.existsSync(t)) fs.renameSync(path.join(old, n), t); } fs.rmSync(old, { recursive: true, force: true }); }
  } catch (e) {} }
  return want; }
function pmsHave(key) { const out = {}; let ds = []; try { ds = fs.readdirSync(pmsDir(key), { withFileTypes: true }); } catch (e) {}
  for (const d of ds) if (d.isDirectory() && /^[a-z0-9-]{1,32}$/.test(d.name)) { try { out[d.name] = JSON.parse(fs.readFileSync(path.join(pmsDir(key), d.name, 'pms.json'), 'utf8')).sha256 || ''; } catch (e) {} }
  return out; }
async function pmsPick(key) {   // the game's parts for this system (PC or console)
  const info = keyInfo(key), man = await fetchManifest(), m = man.games && man.games[info.game]; if (!m || m.type !== 'pge') return null;
  const j = await fetchJSON(m.dist + 'version.json'), pick = isCon(key) && j.console ? j.console : j; return { m, j, pick, mods: pmsOf(pick) }; }
function pmsCatalog(key, mods) { try { fs.mkdirSync(pmsDir(key), { recursive: true });
  fs.writeFileSync(path.join(pmsDir(key), 'catalog.json'), JSON.stringify({ modules: mods.map(x => ({ id: x.id, name: x.name || x.id, desc: x.desc || '', size: +x.unpacked || +x.size || 0, required: !!x.required, default: x.default !== false })) }, null, 1)); } catch (e) {} }
// makes <game>\PMS hold exactly the parts in `want` (and the required ones), at the version's files
// the game reads <game>\PMS\.progress.json to show the download in its own screen (Halo MCC-like)
function pmsProgress(key, o) { try { fs.mkdirSync(pmsDir(key), { recursive: true }); fs.writeFileSync(path.join(pmsDir(key), '.progress.json'), JSON.stringify(Object.assign({ at: Date.now() }, o))); } catch (e) {} }
const pmsLater = new Map();   // key → part ids to remove once the game closes (its files may be in use)
async function pmsSync(key, m, mods, want, tick, live) {
  const dir = pmsDir(key); await fsp.mkdir(dir, { recursive: true }); const have = pmsHave(key);
  for (const x of mods) {
    const on = x.required || want.has(x.id), d = path.join(dir, x.id);
    if (!on) { if (fs.existsSync(d)) {   // gone at once, the game running or not (it reads its parts' files only when it needs them); only a file it holds open waits for it to close
        let ok = true; try { await fsp.rename(d, d + '.del'); } catch (e) { ok = false; }
        if (ok) { await fsp.rm(d + '.del', { recursive: true, force: true, maxRetries: 10 }).catch(() => { const l = pmsLater.get(key) || new Set(); l.add(x.id + '.del'); pmsLater.set(key, l); }); if (live) pmsProgress(key, { id: x.id, state: 'removed' }); }
        else if (live) { const l = pmsLater.get(key) || new Set(); l.add(x.id); pmsLater.set(key, l); pmsProgress(key, { id: x.id, state: 'remove-later' }); }
        else await fsp.rm(d, { recursive: true, force: true, maxRetries: 10 }); } continue; }
    if (pmsLater.has(key)) pmsLater.get(key).delete(x.id);
    if (have[x.id] === x.sha256 && fs.existsSync(path.join(d, 'pms.json'))) continue;
    const tmpZip = path.join(app.getPath('temp'), `ps-${key}-pms-${x.id}-${Date.now()}.zip`), stg = d + '.tmp';
    let got = 0; const total = +x.size || 0, t2 = n => { got += n; tick(n); if (live) pmsProgressT(key, { id: x.id, state: 'download', received: got, total }); };
    try {
      if (live) pmsProgress(key, { id: x.id, state: 'download', received: 0, total });
      await download(x.url || (m.dist + encodeURIComponent(x.file) + '?v=' + x.sha256.slice(0, 16)), t2, tmpZip);
      const h = crypto.createHash('sha256'); await new Promise((res, rej) => fs.createReadStream(tmpZip).on('data', b => h.update(b)).on('end', res).on('error', rej));
      if (h.digest('hex') !== x.sha256) throw new Error('جزء «' + (x.name || x.id) + '» وصل ناقص، جرّب مرة ثانية');
      await fsp.rm(stg, { recursive: true, force: true }); await require('extract-zip')(tmpZip, { dir: stg });
      let info = {}; try { info = JSON.parse(await fsp.readFile(path.join(stg, 'pms.json'), 'utf8')); } catch (e) {}
      await fsp.writeFile(path.join(stg, 'pms.json'), JSON.stringify(Object.assign(info, { id: x.id, name: x.name || info.name || x.id, sha256: x.sha256, at: Date.now() }), null, 1));
      await fsp.rm(d, { recursive: true, force: true, maxRetries: 10 }); await fsp.rename(stg, d);   // in one step: the game sees it whole
      if (live) pmsProgress(key, { id: x.id, state: 'done', received: total, total });
    } catch (e) { if (live) pmsProgress(key, { id: x.id, state: 'error', error: String(e && e.message || e).slice(0, 200) }); throw e; }
    finally { await fsp.rm(tmpZip, { force: true }).catch(() => {}); await fsp.rm(stg, { recursive: true, force: true }).catch(() => {}); }
  }
  for (const k of Object.keys(have)) if (!mods.some(x => x.id === k)) await fsp.rm(path.join(dir, k), { recursive: true, force: true }).catch(() => {});   // parts the game doesn't have any more
  pmsCatalog(key, mods);
  return pmsHave(key); }
let pmsPT = 0; const pmsProgressT = (key, o) => { const n = Date.now(); if (n - pmsPT < 250) return; pmsPT = n; pmsProgress(key, o); };
// a game closed: the parts asked to go while it ran go now
async function pmsAfterStop(key) { const l = pmsLater.get(key); if (!l || !l.size) return; pmsLater.delete(key);
  for (const id of l) await fsp.rm(path.join(pmsDir(key), id), { recursive: true, force: true, maxRetries: 10 }).catch(() => {});
  const reg = readReg(); if (reg[key]) { reg[key].pms = pmsHave(key); reg[key].size = await dirSize(gameDir(key)); await writeReg(reg); } send('ps:installed-changed', {}); }
const pmsToGet = (key, mods, want) => { const have = pmsHave(key); return mods.filter(x => (x.required || want.has(x.id)) && have[x.id] !== x.sha256); };
// add / remove parts of an installed game (a running game is closed first, and started again after)
async function pmsApply(key, ids, onProg) {
  if (!readReg()[key]) throw new Error('اللعبة مو مثبتة');
  if (busy.has(key)) throw new Error('اللعبة تتثبت أو تتحدث الحين، جرّب بعد شوي');
  const r = await pmsPick(key); if (!r) throw new Error('هذي اللعبة ما فيها PMS');
  const want = new Set((ids || []).filter(id => r.mods.some(x => x.id === id)));
  // the game stays open: a part that comes is there for it at once (it watches PMS\); one that goes, goes when it closes
  const live = running.has(key) || pgeAdopted.has(key);
  busy.add(key);
  try {
    let received = 0, last = 0; const total = pmsToGet(key, r.mods, want).reduce((a, x) => a + (+x.size || 0), 0);
    const tick = n => { received += n; const now = Date.now(); if (now - last > 150) { last = now; const p = { id: key, phase: 'download', received, total: total || received }; sendProg(p); onProg && onProg(Object.assign({ text: 'ينزل… ' + Math.round(received / 1e6) + ' / ' + Math.round((total || received) / 1e6) + ' MB' }, p)); } };
    if (total) sendProg({ id: key, phase: 'download', received: 0, total });
    const have = await pmsSync(key, r.m, r.mods, want, tick, live);
    const reg = readReg(); if (reg[key]) { reg[key].pms = have; reg[key].size = await dirSize(gameDir(key)); await writeReg(reg); }
    sendProg({ id: key, phase: 'clear' }); send('ps:installed-changed', {});
    flash('PMS: ' + ((reg[key] || {}).name || key) + ' · تم');
  } catch (e) { sendProg({ id: key, phase: 'clear' }); throw e; } finally { busy.delete(key); }
  return true; }
// asked from inside the game (its "download" button): that part, now, while it plays
async function pmsAdd(key, id, add) {
  const g = readReg()[key]; if (!g) return;
  const r = await pmsPick(key).catch(() => null); const x = r && r.mods.find(m => m.id === id); if (!x) return;
  const cur = Object.keys(pmsHave(key)).filter(k => !(pmsLater.get(key) || new Set()).has(k));
  const ids = add ? [...new Set([...cur, id])] : cur.filter(k => k !== id);
  flash('PMS: ' + (add ? 'يتحمّل ' : 'ينحذف ') + (x.name || id) + ' · ' + (g.name || key));
  try { await pmsApply(key, ids); } catch (e) { pmsProgress(key, { id, state: 'error', error: String(e && e.message || e) }); flash('PMS: ' + (e && e.message || e)); } }
// the window
let pmsWin = null, pmsCtx = null;
function openPms(key, opt) {
  opt = opt || {};
  if (pmsWin && !pmsWin.isDestroyed()) { if (pmsCtx && pmsCtx.key === key) { pmsWin.show(); pmsWin.focus(); return pmsCtx.done; } pmsWin.destroy(); }
  let resolve; const done = new Promise(r => { resolve = r; });
  pmsCtx = { key, mode: opt.mode === 'install' ? 'install' : 'manage', focus: opt.focus || '', resolve, done, pick: opt.pick || null };
  const { screen } = require('electron'), con = isCon(key) || consoleOn, gw = gameWindowOf(key);
  const wa = screen.getPrimaryDisplay().workArea, b = con ? (gw ? gw.getBounds() : screen.getPrimaryDisplay().bounds) : { width: Math.min(760, wa.width), height: Math.min(600, wa.height) };
  pmsWin = new BrowserWindow({ ...b, center: !con, frame: false, resizable: false, show: false, backgroundColor: con ? '#05080e' : '#0b0e15', title: 'PREMIUM Modular System', icon: ICON,
    alwaysOnTop: con || !!running.size, skipTaskbar: false, fullscreen: con && !gw,
    webPreferences: { preload: path.join(__dirname, 'pms-preload.js'), contextIsolation: true, sandbox: true, nodeIntegration: false, backgroundThrottling: false } });
  if (con || running.size) pmsWin.setAlwaysOnTop(true, 'screen-saver');
  pmsWin.setMenu(null);
  pmsWin.loadFile(path.join(__dirname, 'pms.html'));
  pmsWin.once('ready-to-show', () => { if (pmsWin && !pmsWin.isDestroyed()) { pmsWin.show(); pmsWin.focus(); } });
  pmsWin.on('closed', () => { pmsWin = null; if (pmsCtx && pmsCtx.resolve === resolve) { pmsCtx = null; resolve(null); } });
  return done; }
function pmsClose(result) { const c = pmsCtx; pmsCtx = null; if (pmsWin && !pmsWin.isDestroyed()) pmsWin.destroy(); pmsWin = null; if (c) c.resolve(result); }
ipcMain.handle('pms:data', async e => {
  const c = pmsCtx; if (!c || !pmsWin || e.sender !== pmsWin.webContents) return null;
  const r = c.pick || await pmsPick(c.key).catch(() => null); if (!r) return null;
  const g = readReg()[c.key] || {}, have = pmsHave(c.key);
  let free = 0; try { const st = await fsp.statfs(path.dirname(gameDir(c.key)).split(path.sep).slice(0, 1).join(path.sep) + path.sep); free = st.bavail * st.bsize; } catch (e) {}
  const mods = r.mods.map(x => ({ id: x.id, name: x.name || x.id, desc: x.desc || '', size: +x.size || 0, unpacked: +x.unpacked || 0, required: !!x.required, default: x.default !== false, installed: !!have[x.id] }));
  return { key: c.key, mode: c.mode, focus: c.focus, name: g.name || (r.m && r.m.name) || c.key, version: g.version || r.j.version || '', console: isCon(c.key) || consoleOn,
    running: running.has(c.key) || pgeAdopted.has(c.key), base: +g.size ? Math.max(0, +g.size - mods.filter(x => x.installed).reduce((a, x) => a + (x.unpacked || x.size), 0)) : (+r.pick.unpacked || Math.round((+r.pick.size || 0) * 1.15)), baseDl: +r.pick.size || 0, free, modules: mods };
});
ipcMain.handle('pms:act', async (e, what, ids) => {
  const c = pmsCtx; if (!c || !pmsWin || e.sender !== pmsWin.webContents) return false;
  if (what === 'cancel') { pmsClose(null); return true; }
  const list = Array.isArray(ids) ? ids.filter(id => typeof id === 'string' && /^[a-z0-9-]{1,32}$/.test(id)).slice(0, 64) : [];
  if (what === 'choose' && c.mode === 'install') { pmsClose(list); return true; }
  if (what === 'apply' && c.mode === 'manage') {
    const send2 = p => { if (pmsWin && !pmsWin.isDestroyed()) pmsWin.webContents.send('pms:prog', p); };
    await pmsApply(c.key, list, send2); pmsClose(true); return true; }
  throw new Error('bad action');
});
ipcMain.handle('pms:open', guard(async (id, part) => { const key = fromPage(id); if (!readReg()[key]) throw new Error('اللعبة مو مثبتة'); openPms(key, { mode: 'manage', focus: typeof part === 'string' ? part : '' }); return true; }));
ipcMain.handle('pms:status', guard(async id => { const key = fromPage(id); const g = readReg()[key]; if (!g || g.type !== 'pge') return null;
  let cat = []; try { cat = JSON.parse(fs.readFileSync(path.join(pmsDir(key), 'catalog.json'), 'utf8')).modules || []; } catch (e) {}
  const have = pmsHave(key); return { modules: cat.map(x => Object.assign({}, x, { installed: !!have[x.id] })) }; }));
global.__psTest = Object.assign(global.__psTest || {}, { pmsHave, pmsSync, pmsDir, pmsApply, pmsPick, openPms, pmsWin: () => pmsWin, pmsClose });
async function install(id, opts) {
  opts = opts || {}; id = bfKey(id);
  if (!validId(id)) throw new Error('لعبة غير معروفة');
  if (busy.has(id)) return;
  busy.add(id);
  let stage = null, tmpZip = null;
  try {
    const info = keyInfo(id), man = await fetchManifest(), m = man.games && man.games[info.game];
    if (!m) throw new Error('اللعبة مو موجودة في القائمة');
    // BLOCKFALL's own launcher program has one fixed folder and save place on the PC: it can't be a second, separate copy
    if (isCon(id) && m.type === 'bf-launcher') throw new Error('هذي اللعبة على البي سي بس');
    const edition = info.edition;
    let received = 0, last = 0, total = 0;
    const tick = n => { received += n; const now = Date.now(); if (now - last > 150) { last = now; sendProg({ id, phase: 'download', received, total: total || received }); } };
    let entry = m.entry, version, pmsNow;

    const V = m.type === 'bf-launcher' ? bfv(info.game) : null;
    if (m.type === 'bf-launcher' && fs.existsSync(V.exe) && !readReg()[id] && !opts.force) {
      // the launcher is already on this PC (installed before): use it
      try { version = (await fetchJSON(m.parts)).version; } catch (e) { version = ''; }
      entry = V.image;
    } else if (m.type === 'bf-launcher') {
      // BLOCKFALL's official launcher package: encrypted parts on its CDN, unlocked with the studio's access code.
      const P = await fetchJSON(m.parts);
      if (P.enc && !opts.code) throw new Error('تحميل اللانشر يحتاج كود، تواصل مع الاستوديو'); total = P.zipSize || P.size; version = P.version;
      sendProg({ id, phase: 'download', received: 0, total });
      const base = m.site || new URL('..', m.parts).toString();   // part URLs are relative to the game's site root
      const chunks = [];
      for (const part of P.parts) chunks.push(await download(new URL(part.url, base).toString(), tick));
      sendProg({ id, phase: 'extract', received, total: received });
      const zip = P.enc ? decryptBf(Buffer.concat(chunks), P, opts.code) : Buffer.concat(chunks);
      if (P.sha1 && crypto.createHash('sha1').update(zip).digest('hex') !== P.sha1) throw new Error('الملف وصل ناقص، جرّب مرة ثانية');
      tmpZip = path.join(app.getPath('temp'), `ps-${id}-${Date.now()}.zip`);
      await fsp.writeFile(tmpZip, zip);
      stage = V.dir + '.new';
      await fsp.rm(stage, { recursive: true, force: true });
      await require('extract-zip')(tmpZip, { dir: stage });
      const inner = path.join(stage, m.zipRoot || '');
      if (process.platform === 'win32') { try { require('child_process').execSync(`taskkill /IM ${V.image} /F`, { stdio: 'ignore' }); } catch (e) {} }
      await fsp.rm(V.dir, { recursive: true, force: true });
      await fsp.rename(inner, V.dir);
      await bfAppUpdate(m, info.game);   // the launcher program is current before it ever runs
      await fsp.rm(stage, { recursive: true, force: true }); stage = null;
      entry = V.image;
    } else if (m.type === 'manifest') {
      // The game's own update channel: a manifest plus loose files (same source the game's standalone app uses).
      const j = await fetchJSON(m.base + 'manifest.json'); version = j.version; total = m.installSize || 0;
      sendProg({ id, phase: 'download', received: 0, total });
      stage = gameDir(id) + '.new';
      await fsp.rm(stage, { recursive: true, force: true });
      for (const f of j.files) {
        if (typeof f !== 'string' || f.includes('..') || path.isAbsolute(f)) throw new Error('ملف غير صالح في التحديث');
        const dest = path.join(stage, f);
        await fsp.mkdir(path.dirname(dest), { recursive: true });
        await download(m.base + f.split('/').map(encodeURIComponent).join('/'), tick, dest);
      }
      if (m.icon) await download(new URL(m.icon, SITE).toString(), () => {}, path.join(stage, 'icon.ico')).catch(() => {});
      sendProg({ id, phase: 'extract', received, total: received });
      await swapDir(stage, gameDir(id)); stage = null;
    } else if (m.type === 'pge') {
      // a game made with Premium Engine: version.json + one zip (checked with its sha256), unzipped into the game's folder.
      // Most come twice: the PC version and a console version (full controller play, console menus, at most 2 GB), which
      // goes into console\ inside the game's folder and is what runs in console mode.
      // The console installs only the console version (or the game itself when it has none), the PC only the PC version.
      let j = await fetchJSON(m.dist + 'version.json'); version = j.version;
      if (opts.version && opts.version !== j.version) { const vl = await fetchJSON(m.dist + 'versions.json'), e = ((vl && vl.versions) || []).find(x => x.version === opts.version);
        if (!e) throw new Error('الإصدار ' + opts.version + ' مو موجود'); j = e; version = e.version; }
      const bad = x => !x || typeof x !== 'object' || !x.file || /[\\/]|\.\./.test(x.file) || !x.exe || /[\\/]|\.\./.test(x.exe) || !/^[0-9a-f]{64}$/.test(x.sha256 || '') || /\.\./.test(x.zipRoot || '');
      const pick = isCon(id) && j.console ? j.console : j;
      if (bad(pick)) throw new Error('بيانات التحديث غير صالحة');
      total = +pick.size || 0;
      sendProg({ id, phase: 'download', received: 0, total });
      stage = gameDir(id) + '.new';
      await fsp.mkdir(path.dirname(stage), { recursive: true });
      await fsp.rm(stage, { recursive: true, force: true });
      // an update that came out while the game was running was already downloaded and unpacked then: it only goes in now
      if (PREP.has(id)) await PREP.get(id).catch(() => {});
      const ready = await pgeReady(id, pick);
      if (ready) { await fsp.rename(ready, stage); received = total; }
      else { tmpZip = path.join(app.getPath('temp'), `ps-${id}-${Date.now()}.zip`); await pgeFetch(m, pick, tick, tmpZip, stage); tmpZip = null; }
      sendProg({ id, phase: 'extract', received, total: received });
      await stopPgeServer(info.game);
      const procs = pgeProcs.get(id) ? [] : await exeProcs(pick.exe, gameDir(id));
      for (const p of procs) if (!p.win) await killPid(p.pid, true);   // a copy whose window is gone but never ended: it can't hold the update
      if (procs.some(p => p.win)) {   // open (not started from here): ready now, goes in when it closes
        await fsp.rm(nextDir(id), { recursive: true, force: true }); await fsp.rename(stage, nextDir(id)); stage = null;
        await fsp.writeFile(nextMark(id), JSON.stringify({ version, sha256: pick.sha256, at: Date.now() }));
        pgeAdopt(id, pick.exe); sendProg({ id, phase: 'clear' }); flash(`تحديث ${m.name} ${version} نزل · يتثبت أول ما تقفل اللعبة`); return; }
      const old = pgeProcs.get(id); if (old) await stopGame(id).catch(() => {});
      await stopPgeServer(info.game);   // a server of this game running in the background holds its files: it saves and stops first
      // PMS: the parts already in stay through the new version (only the ones that changed come again)
      const oldPms = pmsDir(id), newPms = pmsIn(stage); if (fs.existsSync(oldPms) && !fs.existsSync(newPms)) { await fsp.mkdir(path.dirname(newPms), { recursive: true }).catch(() => {}); await fsp.rename(oldPms, newPms).catch(() => {}); }
      await swapDir(stage, gameDir(id)); stage = null;
      entry = pick.exe;
      const mods = pmsOf(pick);
      if (mods.length || fs.existsSync(pmsDir(id))) {
        const prev = (readReg()[id] || {}).pms;
        const want = new Set(Array.isArray(opts.pms) ? opts.pms : prev ? Object.keys(prev) : mods.filter(x => x.default !== false).map(x => x.id));
        const more = pmsToGet(id, mods, want).reduce((a2, x) => a2 + (+x.size || 0), 0);
        if (more) { total = received + more; sendProg({ id, phase: 'download', received, total }); }
        pmsNow = await pmsSync(id, m, mods, want, tick);
      }
    } else {
      throw new Error('نوع اللعبة غير معروف');
    }

    const reg = readReg(), bf = m.type === 'bf-launcher', one = bf || m.type === 'pge';   // one install for every edition
    const prevG = reg[id];
    const keepNoAuto = prevG && prevG.noAuto;
    reg[id] = { noAuto: opts.version ? (opts.noAuto !== false) : keepNoAuto || undefined, type: m.type, game: info.game, base: pubName(m.name), name: one ? pubName(m.name) : edTitle(pubName(m.name), edition), version, entry, demoPatch: Array.isArray(m.demoPatch) ? m.demoPatch : undefined, account: m.account || undefined, icon: bf ? 'resources/app/icon.ico' : m.type === 'pge' ? entry : 'icon.ico', edition: one ? undefined : edition,
      size: await dirSize(bf ? V.dir : gameDir(id, m)), installedAt: Date.now(), lastPlayed: (readReg()[id] || {}).lastPlayed, pms: pmsNow || undefined };
    if (bf) writeBfAccount();
    await writeReg(reg);
    if (prevG && prevG.name && prevG.name !== reg[id].name) removeShortcuts(prevG);   // the game was renamed: its icons under the old name go
    makeShortcuts(id, reg[id]);
    sendProg({ id, phase: 'done' });
    if (isCon(id) === consoleOn) send('ps:installed-changed', {}); updateTray();
  } catch (e) {
    if (stage) await fsp.rm(stage, { recursive: true, force: true }).catch(() => {});
    sendProg({ id, phase: 'error', error: e.message || String(e) });
    throw e;
  } finally {
    busy.delete(id);
    if (tmpZip) fsp.rm(tmpZip, { force: true }).catch(() => {});
  }
}

function decryptBf(all, P, code) {
  const b64 = s => Buffer.from(s, 'base64');
  let key = null;
  for (const k of P.enc.keys) {
    try {
      const kek = crypto.pbkdf2Sync(Buffer.from(String(code)), b64(k.salt), P.enc.iter, 32, 'sha256');
      const wk = b64(k.wk), d = crypto.createDecipheriv('aes-256-gcm', kek, b64(k.iv));
      d.setAuthTag(wk.subarray(wk.length - 16));
      key = Buffer.concat([d.update(wk.subarray(0, wk.length - 16)), d.final()]); break;
    } catch (e) {}
  }
  if (!key) throw new Error('كود التحميل غير صحيح');
  const d = crypto.createDecipheriv('aes-256-gcm', key, b64(P.enc.iv));
  d.setAuthTag(all.subarray(all.length - 16));
  return Buffer.concat([d.update(all.subarray(0, all.length - 16)), d.final()]);
}

async function uninstall(id) {
  id = bfKey(id);
  if (!validId(id)) throw new Error('لعبة غير معروفة');
  const w = gameWins.get(id); if (w && !w.isDestroyed()) w.close();
  if (pgeProcs.has(id)) await stopGame(id);
  const reg = readReg(), g = reg[id];
  if (g && g.type === 'bf-launcher') {
    const V = bfv(g.game || id);
    try { require('child_process').execSync(`taskkill /IM ${V.image} /F`, { stdio: 'ignore' }); } catch (e) {}
    await fsp.rm(V.dir, { recursive: true, force: true });
    for (const p of [path.join(app.getPath('desktop'), V.name + '.lnk'), path.join(app.getPath('appData'), 'Microsoft', 'Windows', 'Start Menu', 'Programs', V.name + '.lnk')]) { try { fs.rmSync(p, { force: true }); } catch (e) {} }
  } else {   // a program that just closed can hold its files for a moment: tried again for a few seconds
    await fsp.rm(gameDir(id), { recursive: true, force: true, maxRetries: 20, retryDelay: 300 });
    for (const x of [gameDir(id) + '.next', gameDir(id) + '.next.json', gameDir(id) + '.next.tmp']) await fsp.rm(x, { recursive: true, force: true }).catch(() => {});
  }
  if (g && !isCon(id)) removeShortcuts(g);   // the PC's icons belong to the PC's copy
  delete reg[id]; await writeReg(reg);
  send('ps:installed-changed', {}); updateTray();
}

async function dirSize(dir) {
  let total = 0;
  for (const ent of await fsp.readdir(dir, { withFileTypes: true })) {
    const p = path.join(dir, ent.name);
    total += ent.isDirectory() ? await dirSize(p) : (await fsp.stat(p)).size;
  }
  return total;
}

function shortcutPaths(g) {
  const safe = String(g.name).replace(/[\\/:*?"<>|]/g, '').trim() || 'Game';
  return [
    path.join(app.getPath('desktop'), safe + '.lnk'),
    path.join(app.getPath('appData'), 'Microsoft', 'Windows', 'Start Menu', 'Programs', 'Premium Games', safe + '.lnk')
  ];
}
function makeShortcuts(id, g) {
  if (process.platform !== 'win32' || isCon(id)) return;   // the console's games have no icons outside the console
  for (const p of shortcutPaths(g)) {
    try {
      fs.mkdirSync(path.dirname(p), { recursive: true });
      shell.writeShortcutLink(p, 'create', {
        target: process.execPath, args: `--launch=${id}`, cwd: path.dirname(process.execPath),
        icon: gameIconFile(id, g) || path.join(gameDir(id, g), g.icon || 'icon.ico'), iconIndex: 0, description: g.name + ' — Premium Games'
      });
    } catch (e) {}
  }
}
function removeShortcuts(g) { for (const p of shortcutPaths(g)) { try { fs.rmSync(p, { force: true }); } catch (e) {} } }

/* ---------------- game file protocol ---------------- */
function registerGameProtocol() {
  protocol.handle('psgame', req => {
    const u = new URL(req.url), id = u.hostname;
    if (!validId(id)) return new Response('bad game', { status: 400 });
    const root = gameDir(id);
    const rel = decodeURIComponent(u.pathname).replace(/^\/+/, '') || 'index.html';
    const file = path.normalize(path.join(root, rel));
    if (!file.startsWith(root + path.sep)) return new Response('forbidden', { status: 403 });
    const g = readReg()[id];
    if (g && rel === g.entry && ((u.searchParams.get('demo') === '1' && g.demoPatch) || g.account)) {
      let html = fs.readFileSync(file, 'utf8');
      // Demo owners: the game's own demo switch, applied to the entry page as it's served
      if (u.searchParams.get('demo') === '1' && g.demoPatch) html = html.split(g.demoPatch[0]).join(g.demoPatch[1]);
      // Play under the Premium Games account: the game's saved player name is the username, and its name box is locked
      if (g.account) html = html.replace(/<head[^>]*>/i, m => m + accountScript(g.account));
      return new Response(html, { headers: { 'content-type': 'text/html; charset=utf-8' } });
    }
    return net.fetch(pathToFileURL(file).toString());
  });
}

function accountScript(a) {
  const J = v => JSON.stringify(String(v || ''));
  return `<script>(function(){var u=window.PREMIUM_STUDIO&&window.PREMIUM_STUDIO.user;if(!u||!u.username)return;
try{var k=${J(a.store)},o=JSON.parse(localStorage.getItem(k)||'{}');o[${J(a.nickKey || 'nick')}]=u.username;localStorage.setItem(k,JSON.stringify(o));}catch(e){}
var f=${J(a.nickField)};if(!f)return;var lock=function(){var i=document.getElementById(f);if(i&&!i.readOnly){i.readOnly=true;i.value=u.username;i.title='Premium Games';i.style.opacity='.75';}};
new MutationObserver(lock).observe(document.documentElement,{childList:true,subtree:true});})();</script>`;
}

/* ---------------- IPC ---------------- */
const UNKNOWN_MSG = 'حدثت مشكلة غير معروفة، يرجى المحاولة مرة أخرى.';
const userMsg = err => { const m = String((err && err.message) || err || ''); return /[\u0600-\u06FF]/.test(m) ? m : UNKNOWN_MSG; };
function guard(fn) {
  return async (e, ...args) => {
    if (!isTrusted(e.senderFrame && e.senderFrame.url)) throw new Error('غير مسموح');
    // a message the player can read: ours are in Arabic; anything else (a system error, a bug) is "unknown problem"
    try { return await fn(...args); } catch (err) { throw new Error(userMsg(err)); }
  };
}
/* ---------------- Premium Engine: install, update and launch it from Premium Games (like Epic Games Launcher with Unreal) ----------------
   Versions:  engine/versions.json on the site (written by the engine's Windows build)
   Installed: %LOCALAPPDATA%\PremiumStudio\engine\<version>\PremiumEngine.exe   (list in engine.json)
   Projects:  Documents\PremiumEngine\Projects\<Name>\<Name>.pge.json (+ Saved\thumbnail.bmp) — where the editor saves them */
//  The console has its own Premium Engine (its console version): installed in the console's storage, its projects there too
//  (console\engine\home: projects, builds, saves, settings), opened full screen and run with the controller, as a console app.
const ENGINE_ID = 'premium-engine';
const CON_ENGINE = path.join(PGD.console, 'engine'), CON_ENGINE_HOME = path.join(CON_ENGINE, 'home');
const ENGINE_DIR_ = con => con ? CON_ENGINE : PGD.engine;
const ENGINE_DIR = ENGINE_DIR_(false);
const ENGINE_REG = con => path.join(ENGINE_DIR_(con), 'engine.json');
const PROJECTS_DIR = con => con ? path.join(CON_ENGINE_HOME, 'Projects') : path.join(app.getPath('documents'), 'PremiumEngine', 'Projects');
const validVer = v => typeof v === 'string' && /^\d{2}\.\d{2}\.\d{2}$/.test(v);
const engineReg = con => { try { const j = JSON.parse(fs.readFileSync(ENGINE_REG(con), 'utf8')); return j && j.versions ? j : { versions: {} }; } catch (e) { return { versions: {} }; } };
const engineExe = (v, con) => path.join(ENGINE_DIR_(con), v, 'PremiumEngine.exe');
const engineRunning = new Map();   // child pid -> { version, project, con }
function engineInstalled(con) {
  const r = engineReg(con), out = {};
  for (const [v, info] of Object.entries(r.versions)) if (validVer(v) && fs.existsSync(engineExe(v, con))) out[v] = info;
  return out;
}
async function saveEngineReg(fn, con) { const r = engineReg(con); fn(r); await fsp.mkdir(ENGINE_DIR_(con), { recursive: true }); const t = ENGINE_REG(con) + '.tmp'; await fsp.writeFile(t, JSON.stringify(r, null, 1)); await fsp.rename(t, ENGINE_REG(con)); }
async function engineVersions() { const j = await fetchJSON(SITE + 'engine/versions.json'); return { latest: j.latest || '', versions: (j.versions || []).filter(v => validVer(v.version)) }; }
function engineChanged() { send('eng:changed', null); }

async function engineProjects(con) {
  const out = [], root = PROJECTS_DIR(con);
  let dirs = []; try { dirs = await fsp.readdir(root, { withFileTypes: true }); } catch (e) { return out; }
  for (const d of dirs) {
    if (!d.isDirectory()) continue;
    const dir = path.join(root, d.name); let files = []; try { files = await fsp.readdir(dir); } catch (e) { continue; }
    for (const f of files.filter(f => f.toLowerCase().endsWith('.pge.json'))) {
      const file = path.join(dir, f);
      try {
        const st = await fsp.stat(file), j = JSON.parse(await fsp.readFile(file, 'utf8'));
        let thumb = '', thumbAt = 0; const tf = path.join(dir, 'Saved', 'thumbnail.bmp');
        try { const ts = await fsp.stat(tf); if (ts.size < 4e6) { thumb = 'data:image/bmp;base64,' + (await fsp.readFile(tf)).toString('base64'); thumbAt = ts.mtimeMs; } } catch (e) {}
        const levels = Array.isArray(j.levelOrder) ? j.levelOrder.length : Object.keys(j.levels || {}).length;
        out.push({ file, name: String(j.name || f.replace(/\.pge\.json$/i, '')).slice(0, 80), template: String(j.template || ''), engine: String(j.engine || ''), levels, modified: st.mtimeMs, thumb, thumbAt });
      } catch (e) {}
    }
  }
  return out.sort((a, b) => b.modified - a.modified);
}
const engineProjectOk = (f, con) => typeof f === 'string' && f.toLowerCase().endsWith('.pge.json') && path.resolve(f).startsWith(path.resolve(PROJECTS_DIR(con)) + path.sep) && fs.existsSync(f);

async function engineInstall(ver, con) {
  const bk = ENGINE_ID + (con ? CON : '');   // its downloads show in its own system
  if (busy.has(bk)) return; busy.add(bk);
  let tmp = null, stage = null;
  try {
    const list = await engineVersions(); ver = ver || list.latest;
    const v = list.versions.find(x => x.version === ver); if (!v) throw new Error('هذي النسخة مو موجودة');
    if (engineRunningVersion(ver, con)) throw new Error('اقفل المحرك أول');
    let received = 0, last = 0; const total = v.size || 0;
    sendProg({ id: bk, phase: 'download', received: 0, total, name: 'Premium Engine 1 · ' + ver });
    tmp = path.join(app.getPath('temp'), `pe-${ver}-${Date.now()}.zip`);
    await download(v.url, n => { received += n; const now = Date.now(); if (now - last > 150) { last = now; sendProg({ id: bk, phase: 'download', received, total: total || received }); } }, tmp);
    sendProg({ id: bk, phase: 'extract', received, total: received });
    if (v.sha256) { const h = crypto.createHash('sha256'); await new Promise((res, rej) => fs.createReadStream(tmp).on('data', d => h.update(d)).on('end', res).on('error', rej));
      if (h.digest('hex') !== v.sha256) throw new Error('الملف وصل ناقص، جرّب مرة ثانية'); }
    await fsp.mkdir(ENGINE_DIR_(con), { recursive: true }); const dir = path.join(ENGINE_DIR_(con), ver); stage = dir + '.new';
    await fsp.rm(stage, { recursive: true, force: true });
    await require('extract-zip')(tmp, { dir: stage });
    const inner = fs.existsSync(path.join(stage, 'PremiumEngine', 'PremiumEngine.exe')) ? path.join(stage, 'PremiumEngine') : stage;
    if (!fs.existsSync(path.join(inner, 'PremiumEngine.exe'))) throw new Error('ملف المحرك ناقص');
    await fsp.rm(dir, { recursive: true, force: true });
    await fsp.rename(inner, dir);
    await saveEngineReg(r => { r.versions[ver] = { installedAt: Date.now(), size: v.size || 0 }; }, con);
    if (!con) makeEngineShortcut(ver);   // the console's engine has no icons outside the console
    sendProg({ id: bk, phase: 'done', received, total: received });
    engineChanged();
  } catch (e) { sendProg({ id: bk, phase: 'error', error: String(e && e.message || e) }); throw e; }
  finally { busy.delete(bk); if (tmp) fsp.rm(tmp, { force: true }).catch(() => {}); if (stage) fsp.rm(stage, { recursive: true, force: true }).catch(() => {}); }
}
// one Desktop / Start menu icon for the newest installed engine
function makeEngineShortcut(ver) {
  if (process.platform !== 'win32') return;
  const exe = engineExe(ver), opts = { target: exe, cwd: path.dirname(exe), icon: exe, iconIndex: 0, description: 'Premium Engine 1 · ' + ver };
  for (const dir of [app.getPath('desktop'), path.join(app.getPath('appData'), 'Microsoft', 'Windows', 'Start Menu', 'Programs')]) {
    try { shell.writeShortcutLink(path.join(dir, 'Premium Engine 1.lnk'), fs.existsSync(path.join(dir, 'Premium Engine 1.lnk')) ? 'replace' : 'create', opts); } catch (e) {}
  }
}
function removeEngineShortcutsIfTarget(ver) {
  if (process.platform !== 'win32') return;
  for (const dir of [app.getPath('desktop'), path.join(app.getPath('appData'), 'Microsoft', 'Windows', 'Start Menu', 'Programs')]) {
    const l = path.join(dir, 'Premium Engine 1.lnk');
    try { const real = f => { try { return fs.realpathSync.native(f).toLowerCase(); } catch (e) { return path.resolve(f).toLowerCase(); } };   // long names (no RUNNER~1)
      if (real(shell.readShortcutLink(l).target) === real(engineExe(ver))) fs.rmSync(l, { force: true }); } catch (e) {}
  }
}
function engineRunningVersion(ver, con) { for (const r of engineRunning.values()) if (r.version === ver && !!r.con === !!con) return true; return false; }
// the licenses of the account signed in on the page (licenses/{uid} in Firestore): Premium Engine needs the programmer license
let LICENSES = new Set();
ipcMain.handle('lic:set', guard(async ids => { LICENSES = new Set((Array.isArray(ids) ? ids : []).filter(x => typeof x === 'string').slice(0, 32)); return true; }));
const needEngineLicense = () => { if (!LICENSES.has('programmer')) throw new Error('تحتاج رخصة مبرمج عشان تستخدم Premium Engine'); };
function engineLaunch(ver, args, project, con) {
  needEngineLicense();
  const exe = engineExe(ver, con); if (!fs.existsSync(exe)) throw new Error('النسخة مو مثبتة');
  const { spawn } = require('child_process');
  if (con) {   // the console version: one at a time, a console app (Home → Control Center over it, closed from there; it saves as it closes)
    const old = pgeProcs.get(ENG_KEY); if (old && old.exitCode === null) { focusGame(ENG_KEY); return true; }
    fs.mkdirSync(CON_ENGINE_HOME, { recursive: true });
    const ev = path.join(app.getPath('userData'), 'events', 'engine-con.txt'); try { fs.mkdirSync(path.dirname(ev), { recursive: true }); fs.writeFileSync(ev, ''); } catch (e) {}
    blackIn(ENG_KEY, newerVersion(ver, '00.24.00') ? 15000 : 4000);
    const child = spawn(exe, ['--console', '--home', CON_ENGINE_HOME, ...args], { cwd: path.dirname(exe), stdio: 'ignore', windowsHide: false, env: { ...process.env, PREMIUM_GAMES_EVENTS: ev } });
    child.on('error', e => { child.spawnError = String(e && e.message || e); blackDone(ENG_KEY); });
    const evPoll = setInterval(() => { try { if (/^ready$/m.test(fs.readFileSync(ev, 'utf8'))) { clearInterval(evPoll); blackDone(ENG_KEY, 250); } } catch (e) { clearInterval(evPoll); } }, 250);
    setTimeout(() => clearInterval(evPoll), 16000); child.on('exit', () => { clearInterval(evPoll); blackDone(ENG_KEY); });
    pgeProcs.set(ENG_KEY, child); engineRunning.set(child.pid, { version: ver, project: project || '', con: true });
    markRunning(ENG_KEY, { name: 'Premium Engine 1', game: ENGINE_ID }); engineChanged();
    child.on('exit', () => { if (pgeProcs.get(ENG_KEY) === child) pgeProcs.delete(ENG_KEY); engineRunning.delete(child.pid); markStopped(ENG_KEY); engineChanged(); });
    return true;
  }
  // the engine tells when its window is open (a 'ready' line in this file): the black screen then fades away
  const ev = path.join(app.getPath('userData'), 'events', 'engine-' + Date.now() + '.txt'); try { fs.mkdirSync(path.dirname(ev), { recursive: true }); fs.writeFileSync(ev, ''); } catch (e) {}
  const bk = 'engine:' + ev; blackIn(bk, newerVersion(ver, '00.24.00') ? 15000 : 4000);   // builds before 00.24.01 don't say 'ready'
  const child = spawn(exe, args, { cwd: path.dirname(exe), detached: true, stdio: 'ignore', windowsHide: false, env: { ...process.env, PREMIUM_GAMES_EVENTS: ev } });
  child.on('error', () => { blackDone(bk); });
  const evPoll = setInterval(() => { try { if (/^ready$/m.test(fs.readFileSync(ev, 'utf8'))) { clearInterval(evPoll); blackDone(bk, 250); fs.rmSync(ev, { force: true }); } } catch (e) { clearInterval(evPoll); } }, 250);
  setTimeout(() => clearInterval(evPoll), 16000);
  engineRunning.set(child.pid, { version: ver, project: project || '' }); engineChanged();
  child.on('exit', () => { clearInterval(evPoll); blackDone(bk); try { fs.rmSync(ev, { force: true }); } catch (e) {} engineRunning.delete(child.pid); engineChanged(); });
  child.unref();
  return true;
}
async function engineStatus(con) {
  let list = { latest: '', versions: [] }, online = true; try { list = await engineVersions(); } catch (e) { online = false; }
  const inst = engineInstalled(con);
  return { online, latest: list.latest, available: list.versions.map(v => ({ version: v.version, size: v.size || 0, at: v.at || '' })),
    installed: Object.keys(inst).sort((a, b) => b.localeCompare(a, 'en', { numeric: true })).map(v => ({ version: v, installedAt: inst[v].installedAt || 0, dir: path.join(ENGINE_DIR_(con), v) })),
    running: [...engineRunning.values()].filter(r => !!r.con === !!con), projects: await engineProjects(con), projectsDir: PROJECTS_DIR(con), console: !!con };
}
// the page's engine calls go to the system that is open (the PC's engine, or the console's own)
ipcMain.handle('eng:status', guard(async () => engineStatus(consoleOn)));
ipcMain.handle('eng:install', guard(async ver => { if (ver != null && !validVer(ver)) throw new Error('bad version'); await engineInstall(ver, consoleOn); return true; }));
ipcMain.handle('eng:uninstall', guard(async ver => {
  const con = consoleOn;
  if (!validVer(ver)) throw new Error('bad version'); if (engineRunningVersion(ver, con)) throw new Error('اقفل المحرك أول');
  if (!con) removeEngineShortcutsIfTarget(ver);
  await fsp.rm(path.join(ENGINE_DIR_(con), ver), { recursive: true, force: true }); await saveEngineReg(r => { delete r.versions[ver]; }, con);
  const left = Object.keys(engineInstalled(con)).sort((a, b) => b.localeCompare(a, 'en', { numeric: true })); if (left.length && !con) makeEngineShortcut(left[0]);
  engineChanged(); return true; }));
ipcMain.handle('eng:launch', guard(async (ver, project) => {
  if (!validVer(ver)) throw new Error('bad version');
  if (project != null && !engineProjectOk(project, consoleOn)) throw new Error('المشروع مو موجود');
  return engineLaunch(ver, project ? [project] : [], project, consoleOn); }));
ipcMain.handle('eng:new', guard(async (ver, templ, name) => {
  needEngineLicense();
  if (!validVer(ver)) throw new Error('bad version');
  if (!['Blank', 'FirstPerson', 'ThirdPerson'].includes(templ)) throw new Error('قالب غير معروف');
  name = String(name || '').trim(); if (!name || name.length > 40 || /[\\/:*?"<>|]/.test(name)) throw new Error('اسم المشروع ما يصلح');
  // same folder name the editor makes (sanitizeName): ASCII symbols → '_', other letters stay, max 40 UTF-8 bytes
  let folder = name.replace(/[\x00-\x7f]/g, c => /[A-Za-z0-9_-]/.test(c) ? c : '_'); while (Buffer.byteLength(folder) > 40) folder = [...folder].slice(0, -1).join('');
  if (fs.existsSync(path.join(PROJECTS_DIR(consoleOn), folder))) throw new Error('فيه مشروع بنفس الاسم');
  return engineLaunch(ver, ['--new', templ, name], '', consoleOn); }));
ipcMain.handle('eng:showFolder', guard(async what => {
  if (consoleOn) throw new Error('ملفات الكونسل تنفتح من داخل الكونسل');
  if (what === 'projects') { await fsp.mkdir(PROJECTS_DIR(false), { recursive: true }); shell.openPath(PROJECTS_DIR(false)); }
  else if (validVer(what)) shell.openPath(path.join(ENGINE_DIR, what));
  else if (engineProjectOk(what, false)) shell.showItemInFolder(what);
  return true; }));
// projects change while the editor is open (save, new project): tell the page
let engWatch = null;
function watchProjects() { if (engWatch) return; try { fs.mkdirSync(PROJECTS_DIR(false), { recursive: true }); let t = null;
  engWatch = fs.watch(PROJECTS_DIR(false), { recursive: true }, () => { clearTimeout(t); t = setTimeout(engineChanged, 600); }); } catch (e) {} }
app.whenReady().then(watchProjects);
app.whenReady().then(callWatch);
// parts of Premium Engine games from 0.0.66 and before: to where the game reads them
app.whenReady().then(() => { try { for (const [k, v] of Object.entries(readReg())) if (v && v.type === 'pge') pmsDir(k); } catch (e) {} });

// free / total space of the drive the games are installed on (console mode: "تخزين الجهاز")
ipcMain.handle('ps:disk', guard(async () => {
  let dir = PG_ROOT; while (!fs.existsSync(dir) && path.dirname(dir) !== dir) dir = path.dirname(dir);
  const st = await fsp.statfs(dir); return { free: st.bavail * st.bsize, total: st.blocks * st.bsize };
}));
ipcMain.handle('ps:getInstalled', guard(async () => installedFor(consoleOn)));
ipcMain.handle('ps:install', guard(async (id, opts) => { const key = fromPage(id); opts = Object.assign({}, opts || {});
  // PMS: a game with parts asks which ones first (like Halo MCC), unless it's there already or the page chose them
  if (!Array.isArray(opts.pms) && !opts.version && !readReg()[bfKey(key)] && !process.env.PREMIUM_GAMES_ROOT) {
    const r = await pmsPick(bfKey(key)).catch(() => null);
    if (r && r.mods.some(x => !x.required)) { const ids = await openPms(bfKey(key), { mode: 'install' }); if (!ids) return false; opts.pms = ids; } }
  await install(key, opts); return true; }));
ipcMain.handle('ps:getLatest', guard(async () => getLatest()));
ipcMain.handle('ps:uninstall', guard(async id => { await uninstall(fromPage(id)); return true; }));
ipcMain.handle('ps:launch', guard(async (id, edition, opts) => { const ver = opts && typeof opts.version === 'string' && /^[\w.\-]{1,24}$/.test(opts.version) ? opts.version : '';
  await launchWithUpdate(fromPage(id), EDITIONS.includes(edition) ? edition : undefined, { version: ver }); return true; }));
ipcMain.handle('ps:features', guard(async () => ({ editions: true, running: true })));
ipcMain.handle('ps:getRunning', guard(async () => runningList()));
ipcMain.handle('ps:stop', guard(async id => { id = fromPage(id); if (!validId(id)) throw new Error('bad id'); stopGame(id); return true; }));
ipcMain.handle('ps:showFolder', guard(async id => { id = fromPage(id); if (isCon(id)) throw new Error('ملفات الكونسل تبقى داخل الكونسل'); if (validId(id)) shell.openPath(gameDir(id, readReg()[id])); return true; }));
ipcMain.handle('ps:setUser', guard(async u => { await setUser(u); return true; }));
// the editions the player owns, per game (BLOCKFALL's launcher lets them pick among them)
ipcMain.handle('ps:setOwned', guard(async o => {
  if (!currentUser || !o || typeof o !== 'object') return false;
  const owned = {}; for (const [g, eds] of Object.entries(o)) if (validId(g) && Array.isArray(eds)) owned[g] = eds.filter(e => EDITIONS.includes(e));
  if (JSON.stringify(owned) === JSON.stringify(currentUser.owned || {})) return true;
  currentUser.owned = owned; try { fs.writeFileSync(USER_FILE, JSON.stringify(currentUser)); } catch (e) {} writeBfAccount(); return true;
}));
/* ---- accounts remembered on this PC (like Steam): up to 10, switched with one click; the sign-in of each is kept encrypted
   by Windows (safeStorage), only the names and pictures are readable. Log out forgets the account here; Change account keeps it. ---- */
const ACC_FILE = path.join(app.getPath('userData'), 'accounts.json'), ACC_MAX = 10;
const accRead = () => { try { const a = JSON.parse(fs.readFileSync(ACC_FILE, 'utf8')); return Array.isArray(a) ? a : []; } catch (e) { return []; } };
const accWrite = a => { try { fs.writeFileSync(ACC_FILE, JSON.stringify(a)); } catch (e) {} };
const accEnc = t => { const { safeStorage } = require('electron'); return safeStorage.isEncryptionAvailable() ? 'e:' + safeStorage.encryptString(t).toString('base64') : 'p:' + Buffer.from(t).toString('base64'); };
const accDec = t => { const { safeStorage } = require('electron'); if (!t) return null; try { return t.startsWith('e:') ? safeStorage.decryptString(Buffer.from(t.slice(2), 'base64')) : Buffer.from(t.slice(2), 'base64').toString(); } catch (e) { return null; } };
const accPub = a => a.map(x => ({ uid: x.uid, name: x.name, pid: x.pid, av: x.av, at: x.at }));
let sharePick = null;
ipcMain.handle('ps:screenSources', guard(async () => { const { desktopCapturer } = require('electron');
  const l = await desktopCapturer.getSources({ types: ['screen', 'window'], thumbnailSize: { width: 320, height: 180 }, fetchWindowIcons: false });
  return l.filter(x => !/Premium Gems|Premium Games/i.test(x.name) || x.id.startsWith('screen')).slice(0, 24).map(x => ({ id: x.id, name: x.name, screen: x.id.startsWith('screen'), thumb: x.thumbnail && !x.thumbnail.isEmpty() ? x.thumbnail.toDataURL() : '' })); }));
ipcMain.handle('ps:shareSource', guard(async id => { if (typeof id !== 'string' || id.length > 200) return false; sharePick = { id, at: Date.now() }; return true; }));
ipcMain.handle('ps:getOwned', guard(async () => (currentUser && currentUser.owned) || {}));
ipcMain.handle('acc:list', guard(async () => accPub(accRead())));
ipcMain.handle('acc:save', guard(async r => {
  if (!r || typeof r.uid !== 'string' || !/^[\w-]{6,128}$/.test(r.uid) || typeof r.auth !== 'string' || r.auth.length > 20000) return { ok: false };
  const a = accRead(), i = a.findIndex(x => x.uid === r.uid);
  if (i < 0 && a.length >= ACC_MAX) return { ok: false, full: true, max: ACC_MAX };
  const rec = { uid: r.uid, name: String(r.name || '').slice(0, 40), pid: String(r.pid || '').slice(0, 12), av: String(r.av || '').slice(0, 4000), auth: accEnc(r.auth), at: Date.now() };
  if (i >= 0) a.splice(i, 1); a.unshift(rec); accWrite(a); return { ok: true };
}));
ipcMain.handle('acc:auth', guard(async uid => { const x = accRead().find(y => y.uid === uid); return x ? accDec(x.auth) : null; }));
ipcMain.handle('acc:remove', guard(async uid => { accWrite(accRead().filter(x => x.uid !== uid)); return true; }));
const pubSettings = x => ({ limit: x.limit || 0, parental: parentalPublic(), consoleBoot: !!x.consoleBoot, consolePad: x.consolePad !== false, startup: x.startup !== false, sounds: x.sounds !== false, glyphs: x.glyphs || 'auto' });
ipcMain.handle('ps:getSettings', guard(async () => pubSettings(settings())));
/* ---- parental controls (on this PC): a PIN, which games are allowed, and minutes per day ---- */
const pinHash = p => crypto.createHash('sha256').update('ps-parental:' + String(p || '')).digest('hex');
const today = () => new Date().toISOString().slice(0, 10);
function parental() { const x = settings().parental || {}; return { on: !!x.on, pin: x.pin || '', allowed: Array.isArray(x.allowed) ? x.allowed : [], daily: +x.daily || 0, used: x.day === today() ? (+x.used || 0) : 0 }; }
function parentalPublic() { const p = parental(); return { on: p.on, hasPin: !!p.pin, allowed: p.allowed, daily: p.daily, used: Math.round(p.used) }; }
function saveParental(p) { const x = settings(); x.parental = { on: p.on, pin: p.pin, allowed: p.allowed, daily: p.daily, used: p.used, day: today() }; fs.writeFileSync(SETTINGS_FILE(), JSON.stringify(x)); }
function parentalBlocks(gid) {
  const p = parental(); if (!p.on) return '';
  if (p.allowed.length && !p.allowed.includes(gid)) return 'هذي اللعبة مقفولة بالرقابة الأبوية';
  if (p.daily && p.used >= p.daily) return 'خلص وقت اللعب المسموح اليوم';
  return '';
}
ipcMain.handle('ps:setParental', guard(async o => {
  const p = parental();
  if (p.pin && pinHash(o && o.pin) !== p.pin) throw new Error('الرقم السري غلط');
  if (o.newPin != null) { if (!/^\d{4,8}$/.test(String(o.newPin))) throw new Error('الرقم السري من 4 إلى 8 أرقام'); p.pin = pinHash(o.newPin); }
  if ('on' in o) { if (o.on && !p.pin) throw new Error('حط رقم سري أول'); p.on = !!o.on; }
  if (Array.isArray(o.allowed)) p.allowed = o.allowed.filter(validId).slice(0, 50);
  if ('daily' in o) p.daily = Math.max(0, Math.min(1440, +o.daily || 0));
  saveParental(p); return parentalPublic();
}));
// count today's play time and close games when the day's time is over
setInterval(() => {
  const p = parental(); if (!p.on || !running.size) return;
  p.used += 1; saveParental(p);
  if (p.daily && p.used >= p.daily) { flash('⏰ خلص وقت اللعب اليوم'); for (const k of [...running.keys()]) stopGame(k); }
}, 60000);
ipcMain.handle('ps:setSettings', guard(async o => { const cur = settings(); if (o && typeof o === 'object') { if ('limit' in o) cur.limit = Math.max(0, Math.min(1e9, +o.limit || 0));
    for (const k of ['consoleBoot', 'consolePad', 'startup', 'sounds']) if (k in o) cur[k] = !!o[k];
    if ('glyphs' in o && ['auto', 'xbox', 'ps'].includes(o.glyphs)) cur.glyphs = o.glyphs; }
  fs.writeFileSync(SETTINGS_FILE(), JSON.stringify(cur)); applyStartup(cur); return pubSettings(cur); }));
// start with Windows (like a console that's always ready); with console mode on, the PC boots straight into it
function applyStartup(x) { if (!app.isPackaged || process.platform !== 'win32') return; x = x || settings();
  try { app.setLoginItemSettings({ openAtLogin: x.startup !== false, args: x.consoleBoot ? ['--hidden', '--console'] : ['--hidden'] }); } catch (e) {} }
// power menu in console mode: sleep / restart / shut down the PC, like a console
ipcMain.handle('ps:power', guard(async what => power(what)));
async function power(what) {
  if (process.platform !== 'win32') throw new Error('غير مدعوم');
  const { execFile } = require('child_process');
  if (what === 'sleep') execFile('rundll32.exe', ['powrprof.dll,SetSuspendState', '0,1,0']);
  else if (what === 'restart' || what === 'shutdown') { if (running.size) await Promise.all([...running.keys()].map(k => stopGame(k)));
    execFile('shutdown.exe', [what === 'restart' ? '/r' : '/s', '/t', '0']); }
  else if (what === 'quit') setTimeout(() => quitApp(), 50);
  else if (what === 'desktop') { if (mainWin && !mainWin.isDestroyed()) { mainWin.setFullScreen(false); mainWin.minimize(); } }
  else throw new Error('أمر غير معروف');
  return true; }
// back to the console screen when a game closes (like a console does)
ipcMain.handle('ps:focusMain', guard(async () => { if (mainWin && !mainWin.isDestroyed()) { if (mainWin.isMinimized()) mainWin.restore(); mainWin.show(); mainWin.focus(); } return true; }));
// game properties: check the files (download again what's wrong or missing), put the icon back on the desktop
// auto-updates on/off for a game (the game's own versions screen does the same); on again = back to the newest version
ipcMain.handle('ps:autoupdate', guard(async (id, on) => { id = fromPage(id); const reg = readReg(); if (!validId(id) || !reg[id]) throw new Error('مو مثبتة');
  reg[id].noAuto = on ? undefined : true; await writeReg(reg); send('ps:installed-changed', {});
  if (on && !running.has(id) && (reg[id].type === 'pge' || reg[id].type === 'manifest')) { const m = ((await fetchManifest()).games || {})[reg[id].game]; if (m) { const l = await latestOf(m); if (l.version && l.version !== reg[id].version) await install(id, { edition: reg[id].edition }); } }
  return true; }));
ipcMain.handle('ps:verify', guard(async id => { id = fromPage(id); if (!validId(id) || !readReg()[id]) throw new Error('مو مثبتة'); if (running.has(id)) throw new Error('اقفل اللعبة أول'); await install(id, { force: true, edition: readReg()[id].edition }); return true; }));
ipcMain.handle('ps:shortcut', guard(async id => { id = fromPage(id); if (isCon(id)) throw new Error('ألعاب الكونسل تشتغل من الكونسل بس'); const g = readReg()[id]; if (!g) throw new Error('مو مثبتة'); makeShortcuts(id, g); return true; }));
/* ---- Workshop: share BLOCKFALL worlds; subscribed ones go into your worlds next time you play ---- */
ipcMain.handle('ps:myWorlds', guard(async () => {
  const dir = path.join(BF_DATA, 'worlds_export'); let files = []; try { files = (await fsp.readdir(dir)).filter(f => f.endsWith('.json')); } catch (e) { return []; }
  const out = []; for (const f of files) { try { const x = JSON.parse(await fsp.readFile(path.join(dir, f), 'utf8')); out.push({ id: x.meta.id, name: x.meta.name, mode: x.meta.mode, size: x.data.length }); } catch (e) {} }
  return out;
}));
ipcMain.handle('ps:workshopUpload', guard(async (worldId, title, desc) => {
  if (!currentUser || !currentUser.uid) throw new Error('سجّل دخولك');
  const f = path.join(BF_DATA, 'worlds_export', String(worldId).replace(/[^a-z0-9]/gi, '') + '.json');
  const x = JSON.parse(await fsp.readFile(f, 'utf8'));
  const b64 = zlib.gzipSync(Buffer.from(x.data, 'utf8'), { level: 9 }).toString('base64'); if (b64.length > 8e6) throw new Error('العالم كبير مرة (الحد 6 ميجا مضغوط)');
  const parts = []; for (let i = 0; i < b64.length; i += 700000) parts.push(b64.slice(i, i + 700000));
  const id = 'w' + Date.now().toString(36) + crypto.randomBytes(3).toString('hex');
  const t = await fbToken(); if (!t) throw new Error('ما قدرت أوصل لحسابك');
  const writes = [{ update: { name: `${FB_DB}/workshop/${id}`, fields: { game: { stringValue: 'blockfall' }, author: { stringValue: currentUser.uid }, authorName: { stringValue: currentUser.username || '' },
      title: { stringValue: String(title || x.meta.name || 'عالم').slice(0, 60) }, desc: { stringValue: String(desc || '').slice(0, 600) }, mode: { stringValue: String(x.meta.mode || 'c').slice(0, 4) },
      parts: { integerValue: String(parts.length) }, size: { integerValue: String(x.data.length) }, subs: { integerValue: '0' } } }, updateTransforms: [{ fieldPath: 'at', setToServerValue: 'REQUEST_TIME' }], currentDocument: { exists: false } }];
  parts.forEach((d, i) => writes.push({ update: { name: `${FB_DB}/workshop/${id}/parts/${i}`, fields: { d: { stringValue: d } } } }));
  const r = await net.fetch(`https://firestore.googleapis.com/v1/${FB_DB}:commit`, { method: 'POST', headers: { authorization: 'Bearer ' + t, 'content-type': 'application/json' }, body: JSON.stringify({ writes }) });
  if (!r.ok) throw new Error('ما ارتفع (' + r.status + ')');
  return id;
}));
ipcMain.handle('ps:workshopGet', guard(async (id, name, mode) => {
  if (!/^[a-z0-9]{4,40}$/i.test(String(id))) throw new Error('bad id');
  const t = await fbToken(); if (!t) throw new Error('ما قدرت أوصل لحسابك');
  const meta = await fbGet(`workshop/${id}`); if (!meta) throw new Error('انحذف من الورشة');
  const n = +meta.fields.parts.integerValue; let b64 = '';
  for (let i = 0; i < n; i++) { const d = await fbGet(`workshop/${id}/parts/${i}`); if (!d) throw new Error('ناقص'); b64 += d.fields.d.stringValue; }
  const data = zlib.gunzipSync(Buffer.from(b64, 'base64')).toString('utf8');
  const dir = path.join(BF_DATA, 'workshop_import'); await fsp.mkdir(dir, { recursive: true });
  await fsp.writeFile(path.join(dir, id + '.json'), JSON.stringify({ name: String(name || meta.fields.title.stringValue).slice(0, 40), mode: mode || meta.fields.mode.stringValue, data }));
  return true;
}));

// Remote Play Together: which game window the store may share, and the friend's keys/mouse for it
let shareWin = '';
ipcMain.handle('ps:shareGame', guard(async id => { id = fromPage(id); if (!validId(id) || !gameWins.has(id)) throw new Error('شغّل اللعبة أول'); shareWin = id; return true; }));
ipcMain.handle('ps:remoteInput', guard(async (id, ev) => { id = fromPage(id);
  const w = gameWins.get(id); if (!w || w.isDestroyed() || id !== shareWin || !ev || typeof ev !== 'object') return false;
  const T = ['keyDown', 'keyUp', 'char', 'mouseDown', 'mouseUp', 'mouseMove', 'mouseWheel'];
  if (!T.includes(ev.type)) return false;
  const [cw, ch] = w.getContentSize(), e = { type: ev.type };
  if (ev.type.startsWith('mouse')) { e.x = Math.round(Math.max(0, Math.min(1, +ev.x || 0)) * cw); e.y = Math.round(Math.max(0, Math.min(1, +ev.y || 0)) * ch); e.button = ['left', 'middle', 'right'][+ev.button || 0] || 'left'; e.clickCount = 1;
    if (ev.type === 'mouseWheel') { e.deltaX = +ev.dx || 0; e.deltaY = -(+ev.dy || 0); } }
  else e.keyCode = String(ev.key || '').slice(0, 20);
  try { w.webContents.sendInputEvent(e); } catch (er) {} return true;
}));
// full screen covers the whole screen (the taskbar too): a maximized window is first set back to normal, else Windows keeps the
// taskbar showing; leaving full screen puts it back as it was
let fsWasMax = false;
ipcMain.handle('ps:fullscreen', guard(async on => { if (!mainWin || mainWin.isDestroyed()) return true; on = !!on;
  if (on) { if (!mainWin.isFullScreen()) { fsWasMax = mainWin.isMaximized(); if (fsWasMax) mainWin.unmaximize(); mainWin.setFullScreen(true); } mainWin.show(); mainWin.focus(); }
  else if (mainWin.isFullScreen()) { mainWin.setFullScreen(false); if (fsWasMax) { fsWasMax = false; setTimeout(() => { try { if (mainWin && !mainWin.isDestroyed() && !mainWin.isFullScreen()) mainWin.maximize(); } catch (e) {} }, 250); } }
  return true; }));
/* ---- TV apps in console mode (YouTube, like on the PS5): the site's TV version in its own full-screen window,
   driven by the controller. Its sign-in is kept in its own storage. Home / F1 / the controller's guide button closes it. ---- */
const TV_UA = 'Mozilla/5.0 (PS4; Leanback Shell) Gecko/20100101 Firefox/65.0 LeanbackShell/01.00.01.75 Sony PS4/ (PS4, , no, CH)';
const TV_APPS = { youtube: { url: 'https://www.youtube.com/tv', title: 'YouTube', partition: 'persist:tv-youtube', hosts: /(^|\.)(youtube\.com|google\.com|googlevideo\.com|ytimg\.com|gstatic\.com|youtube-nocookie\.com|youtu\.be)$/ } };
let tvWin = null;
function closeTv() { if (tvWin && !tvWin.isDestroyed()) tvWin.close(); }
function openTv(app) {
  const a = TV_APPS[app]; if (!a) throw new Error('bad app');
  if (tvWin && !tvWin.isDestroyed()) { focusGame(TV_KEY); return; }
  const w = tvWin = new BrowserWindow({ fullscreen: true, backgroundColor: '#000000', title: a.title, autoHideMenuBar: true, show: false,
    webPreferences: { partition: a.partition, preload: path.join(__dirname, 'tv-preload.js'), contextIsolation: true, sandbox: true, nodeIntegration: false, backgroundThrottling: false } });
  w.tvApp = app; w.consoleMode = true; w.setMenu(null);
  markRunning(TV_KEY, { name: 'YouTube', game: 'youtube' });
  w.webContents.setUserAgent(TV_UA);
  w.webContents.setWindowOpenHandler(() => ({ action: 'deny' }));
  w.webContents.on('will-navigate', (e, url) => { try { if (!a.hosts.test(new URL(url).hostname)) e.preventDefault(); } catch (x) { e.preventDefault(); } });
  w.webContents.on('before-input-event', (e, i) => { if (i.type === 'keyDown' && (i.key === 'Home' || i.key === 'F1')) { e.preventDefault(); homePressed(false); } });
  w.once('ready-to-show', () => { if (!w.isDestroyed()) { w.show(); w.focus(); } });
  w.on('closed', () => { if (tvWin === w) tvWin = null; markStopped(TV_KEY);
    if (mainWin && !mainWin.isDestroyed()) { mainWin.show(); mainWin.focus(); mainWin.webContents.send('tv:closed', app); } });
  w.loadURL(a.url);
}
ipcMain.handle('tv:open', guard(async app => { openTv(String(app || '')); return true; }));
ipcMain.handle('tv:close', guard(async () => { closeTv(); return true; }));
ipcMain.handle('tv:state', guard(async () => tvWin && !tvWin.isDestroyed() ? { app: tvWin.tvApp, url: tvWin.webContents.getURL(), title: tvWin.webContents.getTitle(), ua: tvWin.webContents.getUserAgent(), visible: tvWin.isVisible() } : null));
// controller buttons from the TV window become real key presses (the TV site is driven by the keyboard)
const TV_KEYS = { up: 'Up', down: 'Down', left: 'Left', right: 'Right', a: 'Enter', b: 'Escape', x: 'MediaPlayPause', lb: 'MediaPreviousTrack', rb: 'MediaNextTrack' };
ipcMain.on('tv:pad', (e, k) => {
  if (!tvWin || tvWin.isDestroyed() || e.sender !== tvWin.webContents) return;
  if (k === 'guide') { if (!nativePad()) homePressed(false); return; }   // Home over YouTube: the Control Center (YouTube keeps playing)
  const code = TV_KEYS[k]; if (!code) return;
  tvWin.webContents.sendInputEvent({ type: 'keyDown', keyCode: code });
  if (code === 'Enter') tvWin.webContents.sendInputEvent({ type: 'char', keyCode: '\r' });
  tvWin.webContents.sendInputEvent({ type: 'keyUp', keyCode: code });
});
ipcMain.handle('ps:retryOnline', guard(async () => { if (mainWin) mainWin.loadURL(SITE, FRESH); return true; }));
// Game achievements: a game calls PREMIUM_STUDIO.achieve('id'); it's kept on the player's account
ipcMain.on('game:achieve', (e, aid) => {
  const key = [...gameWins].find(([, w]) => !w.isDestroyed() && w.webContents === e.sender);
  if (!key || !currentUser || !currentUser.uid || typeof aid !== 'string' || !/^[a-z0-9_-]{1,40}$/i.test(aid)) return;
  grantTrophy((readReg()[key[0]] || {}).game || key[0].split('--')[0], aid);
});
// a trophy on the player's account (once: it isn't written again)
const granted = new Set();
function grantTrophy(game, aid) {
  if (!currentUser || !currentUser.uid || !validId(game) || !/^[a-z0-9_-]{1,40}$/i.test(aid) || granted.has(currentUser.uid + game + aid)) return;
  granted.add(currentUser.uid + game + aid);
  fbCommit([{ update: { name: `${FB_DB}/users/${currentUser.uid}/achievements/${game}__${aid}`, fields: { game: { stringValue: game }, id: { stringValue: aid } } },
    currentDocument: { exists: false }, updateTransforms: [{ fieldPath: 'at', setToServerValue: 'REQUEST_TIME' }] }]).catch(() => {});
  if (consoleOn) csLog('trophy', { game, id: aid });
}
ipcMain.on('game:guide', (e, long) => { for (const [k, w] of gameWins) if (w && !w.isDestroyed() && w.webContents === e.sender) { if (consoleOn || w.consoleMode) { if (!nativePad()) homePressed(!!long); } else if (!long) toggleOverlay(k); break; } });
ipcMain.on('game:exit', e => { const w = BrowserWindow.fromWebContents(e.sender); if (w) w.close(); });
ipcMain.on('game:nick', e => { e.returnValue = playerName(); });
ipcMain.on('game:user', e => { e.returnValue = currentUser && currentUser.username ? { username: currentUser.username, name: currentUser.name, pid: currentUser.pid, email: currentUser.email } : null; });
ipcMain.on('app:version', e => { e.returnValue = VERSION_LABEL; });

/* ---------------- deep links + startup ---------------- */
function argValue(argv, name) { const a = argv.find(x => x.startsWith(`--${name}=`)); return a ? a.split('=')[1] : null; }
function handleDeepLink(url) {
  // premiumstudio://game/<id>  → open store page;  premiumstudio://launch/<id> → start the game
  try {
    const u = new URL(url), kind = u.hostname, id = u.pathname.replace(/^\/+/, '').split('/')[0];
    // a game in its own program asks for the console's Control Center (Home button) or the home screen (Home held)
    if (kind === 'overlay' || kind === 'home') { if (running.size) homePressed(kind === 'home'); else createMain(consoleOn ? 'bigpicture' : ''); return; }
    if (kind === 'launch' && validId(id) && !isCon(id) && installedNow()[bfKey(id)]) return playFromOutside(bfKey(id));
    if (kind === 'play' && validId(id)) {
      const mine = Object.entries(installedFor(false)).filter(([k, v]) => (v.game || k.split('--')[0]) === id)
        .sort((a, b) => ((b[1].lastPlayed || 0) - (a[1].lastPlayed || 0)) || (EDITIONS.indexOf(b[1].edition) - EDITIONS.indexOf(a[1].edition)));
      if (mine.length) return playFromOutside(mine[0][0]);
      return createMain('library');
    }
    if (kind === 'install' && validId(id)) return createMain(id.split('--')[0], 'install=' + encodeURIComponent(id));
    if (kind === 'pms' && validId(id)) { const seg = u.pathname.replace(/^\/+/, '').split('/'), part = decodeURIComponent(seg[1] || ''), how = seg[2] || ''; const key = bfKey(id);
      if (readReg()[key] && /^[a-z0-9-]{1,32}$/.test(part) && (how === 'install' || how === 'remove')) { pmsAdd(key, part, how === 'install'); return; }
      if (readReg()[key]) { openPms(key, { mode: 'manage', focus: /^[a-z0-9-]{1,32}$/.test(part) ? part : '' }); return; }
      return createMain(id.split('--')[0]); }
    createMain(validId(id) ? id : (kind === 'library' ? 'library' : ''));
  } catch (e) { createMain(); }
}
function handleArgv(argv, firstRun) {
  if (argv.includes('--keeper') && !(firstRun && argv.includes('--show'))) return true;   // the keeper only makes sure Premium Games runs: nothing to show
  const launch = argValue(argv, 'launch');
  const link = argv.find(a => a.startsWith('premiumstudio://'));
  if (launch && validId(launch) && !isCon(launch) && installedNow()[bfKey(launch)]) { playFromOutside(bfKey(launch)); return true; }
  if (link) { handleDeepLink(link); return true; }
  const consoleBoot = argv.includes('--console') || (firstRun && settings().consoleBoot);
  if (consoleBoot) { createMain('bigpicture'); return true; }   // console mode: straight to the big screen
  if (firstRun && (argv.includes('--hidden') || argv.includes('--keeper')) && !argv.includes('--show')) return true;   // started with Windows: stay in the tray
  createMain(); return true;
}

/* ---------------- updates (like Steam) ----------------
   On start: check; if there's a new version, a small window shows the download, then it installs and restarts by itself.
   While running: checks every 30 minutes and installs as soon as no game is running or installing. */
const PENDING = path.join(app.getPath('userData'), 'pending-start.json');
/* (0.0.57) like Steam, Premium Games is always running: closed by any means (its menu, Task Manager, a crash) it starts again
   by itself in the tray a few seconds later. A small watcher waits for it to end and starts it again (not while it is
   installing its own update: the update starts it), and Windows checks every 10 minutes too, in case the watcher was ended. */
const UPDATING = path.join(app.getPath('userData'), 'updating.flag');
function startKeeper() {
  if (process.platform !== 'win32' || !app.isPackaged || process.env.PREMIUM_GAMES_ROOT) return;
  const cp = require('child_process'), q = v => String(v).replace(/'/g, "''"), exe = process.execPath;
  const LOG = path.join(app.getPath('userData'), 'keeper.log'), PS1 = path.join(app.getPath('userData'), 'keeper.ps1');
  const log = m => { try { fs.appendFileSync(LOG, new Date().toISOString() + ' app: ' + m + '\n'); } catch (e) {} };
  try { if (fs.statSync(LOG).size > 200000) fs.rmSync(LOG, { force: true }); } catch (e) {}
  // a small watcher (a script file, no encoded command): waits for this Premium Games to end, then starts it again
  const ps = `param([int]$p)
$exe='${q(exe)}'; $flag='${q(UPDATING)}'; $log='${q(LOG)}'
function L($m) { try { Add-Content -Path $log -Value ((Get-Date).ToString('o') + ' keeper: ' + $m) } catch {} }
L "watching $p"
try { Wait-Process -Id $p -ErrorAction Stop } catch { L "wait: $_" }
L "ended"
Start-Sleep -Seconds 3
$nm = [IO.Path]::GetFileNameWithoutExtension($exe)
while ((Test-Path $flag) -and (((Get-Date) - (Get-Item $flag).LastWriteTime).TotalMinutes -lt 10)) { if (Get-Process -Name $nm -ErrorAction SilentlyContinue) { L "updated copy is running"; break }; L "updating: wait"; Start-Sleep -Seconds 5 }
$on = Get-Process -Name ([IO.Path]::GetFileNameWithoutExtension($exe)) -ErrorAction SilentlyContinue
if (-not $on) { L "starting again"; try { Start-Process -FilePath $exe -ArgumentList '--keeper','--show' -ErrorAction Stop } catch { L "start: $_" } } else { L "already running" }
`;
  try { fs.writeFileSync(PS1, '\ufeff' + ps); } catch (e) { log('ps1: ' + e.message); }
  // started by Windows (WMI), not as our child: a detached PowerShell without a console quits at once, and a child dies with us
  const cmdline = `powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -WindowStyle Hidden -File "${PS1}" ${process.pid}`;
  const launcher = `$r = Invoke-CimMethod -ClassName Win32_Process -MethodName Create -Arguments @{ CommandLine = '${q(cmdline)}'; ProcessStartupInformation = (New-CimInstance -ClassName Win32_ProcessStartup -ClientOnly -Property @{ ShowWindow = [uint16]0 }) }; "$($r.ReturnValue) $($r.ProcessId)"`;
  try { cp.execFile('powershell.exe', ['-NoProfile', '-NonInteractive', '-Command', launcher], { windowsHide: true, timeout: 30000 }, (e, o, er) => log('watcher: ' + (e ? (er || e.message).trim() : String(o).trim()) + ' for ' + process.pid)); } catch (e) { log('watcher: ' + e.message); }
  // and Windows itself checks every minute (and at sign-in), in case the watcher was ended too
  try { cp.execFile('schtasks', ['/Create', '/F', '/SC', 'MINUTE', '/MO', '1', '/TN', 'Premium Games', '/TR', `"${exe}" --keeper`], { windowsHide: true }, (e, o, er) => log('task: ' + (e ? (er || e.message).trim() : 'ok'))); } catch (e) { log('task: ' + e.message); }
}
// (0.0.59) like Steam, the program itself is in C:\Program Files\Premium Games\App: once Windows lets it write there, it
// installs itself there (its own installer, quietly) and the old copy is removed; game icons point to the new place
const PF_APP = path.join(PF_ROOT, 'APP');
const underPF = p => path.resolve(p).toLowerCase().startsWith(path.resolve(PF_APP).toLowerCase() + path.sep);
function selfPlace() {
  if (process.platform !== 'win32' || !app.isPackaged || process.env.PREMIUM_GAMES_ROOT) return;
  const lastF = path.join(app.getPath('userData'), 'last-exe.json'); let last = ''; try { last = JSON.parse(fs.readFileSync(lastF, 'utf8')).exe; } catch (e) {}
  if (last !== process.execPath) { try { fs.writeFileSync(lastF, JSON.stringify({ exe: process.execPath })); } catch (e) {}
    if (last) try { for (const [id, g] of Object.entries(readReg())) if (g && g.type !== 'bf-launcher') makeShortcuts(id, g); } catch (e) {} }
  if (underPF(process.execPath)) {   // the old copy goes
    const old = path.join(LOCAL, 'Programs', 'premium-studio');
    if (fs.existsSync(old)) setTimeout(() => { try { fs.rmSync(old, { recursive: true, force: true, maxRetries: 10 }); } catch (e) {} }, 15000);
    return; }
  if (PG_ROOT !== PF_ROOT || !canWrite(PF_APP)) return;
  const triedF = path.join(app.getPath('userData'), 'self-move.json'); let tried = 0; try { tried = JSON.parse(fs.readFileSync(triedF, 'utf8')).at; } catch (e) {}
  if (Date.now() - tried < 30 * 60000) return;
  (async () => { try {
    const url = `https://github.com/premiumstudiogames/premiumstudiogames.github.io/releases/download/v${app.getVersion()}/PremiumStudioSetup.exe`;
    const res = await net.fetch(url); if (!res.ok) return;
    const f = path.join(app.getPath('temp'), 'PremiumGamesSetup-' + app.getVersion() + '.exe'); fs.writeFileSync(f, Buffer.from(await res.arrayBuffer()));
    const go = () => { if (running.size || busy.size || PREP.size) return setTimeout(go, 20000);
      try { fs.writeFileSync(triedF, JSON.stringify({ at: Date.now() })); } catch (e) {}
      const show = mainWin && !mainWin.isDestroyed() && mainWin.isVisible();
      try { fs.writeFileSync(PENDING, JSON.stringify({ at: Date.now(), argv: ['--hidden'].concat(show ? ['--show'] : []) })); } catch (e) {}
      if (show) flash('بريميوم جيمز ينتقل إلى C:\\Program Files… يرجع بعد ثواني');
      markUpdating(); require('child_process').spawn(f, ['/S', '--force-run'], { detached: true, stdio: 'ignore', windowsHide: true }).unref();
      setTimeout(() => { quitting = true; app.exit(0); }, 800); };
    go(); } catch (e) {} })(); }
const markUpdating = () => { try { fs.writeFileSync(UPDATING, String(Date.now())); } catch (e) {} };
function updaterWindow() {
  const w = new BrowserWindow({ width: 420, height: 170, frame: false, resizable: false, alwaysOnTop: true, show: false, backgroundColor: '#11151f', title: 'Premium Games', icon: ICON, webPreferences: { sandbox: true, contextIsolation: true } });
  w.loadURL('data:text/html;charset=utf-8,' + encodeURIComponent(`<!doctype html><html dir="rtl"><head><meta charset="utf-8"><style>
    *{box-sizing:border-box;margin:0}body{font-family:"Segoe UI",Tahoma,sans-serif;background:#11151f;color:#e8ecf3;height:100vh;padding:22px;border:1px solid #2c3446;-webkit-app-region:drag;user-select:none}
    .ps{display:inline-block;background:#000;border:1px solid #2c3446;border-radius:5px;padding:3px 8px;font:700 20px sans-serif;direction:ltr}.ps i{font-style:normal;color:#fff}.ps i+i{color:#ffcc1f}
    h1{font-size:17px;margin:14px 0 6px}#t{color:#9aa4b8;font-size:13px}.bar{height:5px;background:#0b0f16;margin-top:14px}.bar i{display:block;height:100%;width:0;background:#ffcc1f;transition:width .3s}
    </style></head><body><img class="ps" src="${LOGO_URI()}" alt="PREMIUM GAMES" style="height:22px;width:auto;border:0;padding:0;background:none;vertical-align:middle"><h1>يتحدّث Premium Games</h1><div id="t">يتحقق من التحديثات…</div><div class="bar"><i id="b"></i></div></body></html>`));
  w.once('ready-to-show', () => { if (!w.isDestroyed()) w.show(); });
  const set = (t, pct) => { if (!w.isDestroyed()) w.webContents.executeJavaScript(`document.getElementById('t').textContent=${JSON.stringify(t)};${pct != null ? `document.getElementById('b').style.width='${pct}%'` : ''}`).catch(() => {}); };
  return { w, set };
}
async function startupUpdate(argv) {
  let autoUpdater; try { ({ autoUpdater } = require('electron-updater')); } catch (e) { return false; }
  autoUpdater.autoDownload = false; autoUpdater.autoInstallOnAppQuit = true;
  let info = null;
  try { const r = await Promise.race([autoUpdater.checkForUpdates(), new Promise(res => setTimeout(() => res(null), 8000))]); info = r && r.updateInfo; } catch (e) { return false; }
  if (!info || !info.version || !vgt(info.version, app.getVersion())) return false;
  const quiet = argv.includes('--hidden');
  const ui = quiet ? null : updaterWindow();
  if (ui) ui.set('ينزّل النسخة ' + info.version.split('.').map(n => n.padStart(2, '0')).join('.') + '…', 0);
  autoUpdater.on('download-progress', p => ui && ui.set(`ينزّل التحديث… ${Math.round(p.percent || 0)}%`, Math.round(p.percent || 0)));
  try {
    await Promise.race([autoUpdater.downloadUpdate(), new Promise((_, rej) => setTimeout(() => rej(new Error('timeout')), 10 * 60000))]);
  } catch (e) { if (ui && !ui.w.isDestroyed()) ui.w.destroy(); return false; }   // couldn't update now: open normally, try again later
  updLog('downloaded ' + info.version + ' at start: installing'); if (ui) ui.set('يثبّت التحديث ويرجع يفتح…', 100);
  try { fs.writeFileSync(PENDING, JSON.stringify({ at: Date.now(), argv: argv.filter(a => a.startsWith('--launch=') || a.startsWith('premiumstudio://') || a === '--hidden' || a === '--console') })); } catch (e) {}
  quitting = true;
  markUpdating(); setTimeout(() => { try { autoUpdater.quitAndInstall(true, true); } catch (e) { app.relaunch(); app.exit(0); } }, 600);
  return true;
}
function backgroundUpdates() {
  let autoUpdater; try { ({ autoUpdater } = require('electron-updater')); } catch (e) { return; }
  autoUpdater.autoDownload = true; autoUpdater.autoInstallOnAppQuit = true;
  let ready = false;
  // compulsory and right away, like the player asked: only an install in progress is waited for (at most 3 minutes); open games
  // keep running (they are their own programs) and are found again after the restart
  let waitFrom = 0;
  const apply = () => { if (!ready) return; if (busy.size || stopping.size || PREP.size) { if (!waitFrom) waitFrom = Date.now(); if (Date.now() - waitFrom < 3 * 60000) return; }
    flash('بريميوم جيمز يتحدث الحين… يرجع بعد ثواني');
    try { fs.writeFileSync(PENDING, JSON.stringify({ at: Date.now(), argv: ['--hidden'].concat(mainWin && !mainWin.isDestroyed() && mainWin.isVisible() ? ['--show'] : []) })); } catch (e) {}
    quitting = true; markUpdating(); updLog('installing the downloaded update'); try { autoUpdater.quitAndInstall(true, true); } catch (e) { updLog('quitAndInstall: ' + (e && e.message)); quitting = false; } };
  autoUpdater.on('update-downloaded', i => { ready = true; updLog('downloaded ' + (i && i.version)); setTimeout(apply, 1500); });
  autoUpdater.on('error', e => updLog('updater error: ' + (e && e.message || e)));
  setInterval(apply, 15000);
  const check = () => autoUpdater.checkForUpdates().catch(() => {});
  setTimeout(check, 20000); setInterval(check, 5 * 60000);   // every 5 minutes (was 30)
}

// (0.0.65) an update is installing: the keeper (the every-minute task / the watcher) must not start the old copy in the middle of it
// (that kept the files busy, so updates downloaded but never installed). The new version clears the mark when it is up.
const updLog = m => { try { const f = path.join(app.getPath('userData'), 'update.log'); try { if (fs.statSync(f).size > 200000) fs.rmSync(f, { force: true }); } catch (e) {} fs.appendFileSync(f, new Date().toISOString() + ' ' + app.getVersion() + ' ' + m + '\n'); } catch (e) {} };
const updatingNow = () => { try { return Date.now() - fs.statSync(UPDATING).mtimeMs < 10 * 60000; } catch (e) { return false; } };
if (process.argv.includes('--keeper') && updatingNow()) { updLog('keeper start skipped: an update is installing'); app.exit(0); }
if (!app.requestSingleInstanceLock()) {
  app.quit();
} else {
  if (process.defaultApp && process.argv.length >= 2) app.setAsDefaultProtocolClient('premiumstudio', process.execPath, [path.resolve(process.argv[1])]);
  else app.setAsDefaultProtocolClient('premiumstudio');
  app.setAppUserModelId('com.premiumstudio.client');
  app.on('second-instance', (e, argv) => handleArgv(argv, false));
  app.whenReady().then(async () => {
    Menu.setApplicationMenu(null);
    registerGameProtocol();
    migrateBf();
    migrateReg();
    renameLegacy();
    try { pgIcons(); } catch (e) {}
    // (0.0.57) the engine is now called «Premium Engine 1»: its icons are renamed (never two)
    if (process.platform === 'win32') for (const dir of [app.getPath('desktop'), path.join(app.getPath('appData'), 'Microsoft', 'Windows', 'Start Menu', 'Programs')]) {
      const o = path.join(dir, 'Premium Engine.lnk'), n = path.join(dir, 'Premium Engine 1.lnk');
      try { if (fs.existsSync(o)) { if (!fs.existsSync(n)) { const d = shell.readShortcutLink(o); shell.writeShortcutLink(n, 'create', Object.assign({}, d, { description: 'Premium Engine 1' })); } fs.rmSync(o, { force: true }); } } catch (e) {} }
    if (PG_MOVED) try { for (const [id, g] of Object.entries(readReg())) if (g && g.type !== 'bf-launcher') makeShortcuts(id, g); } catch (e) {}
    // the store may use the microphone (voice chat) and share a game window (Remote Play); nothing else
    const { session, desktopCapturer } = require('electron');
    session.defaultSession.setPermissionRequestHandler((wc, perm, cb, d) => cb((recWin && !recWin.isDestroyed() && wc === recWin.webContents && perm === 'media') || (isTrusted(d && d.requestingUrl) && ['media', 'notifications', 'fullscreen', 'clipboard-sanitized-write'].includes(perm))));
    session.defaultSession.setPermissionCheckHandler((wc, perm, origin) => (recWin && !recWin.isDestroyed() && wc === recWin.webContents) || ((origin && origin.startsWith(SITE_ORIGIN)) ? ['media', 'notifications', 'fullscreen'].includes(perm) : false));
    session.defaultSession.setDisplayMediaRequestHandler(async (req, cb) => {
      // a screen or a window the player picked to share in a call (Premium Community), like Discord
      if (sharePick && Date.now() - sharePick.at < 60000) { try { const id = sharePick.id; sharePick = null;
        const src = (await desktopCapturer.getSources({ types: ['screen', 'window'] })).find(x => x.id === id); return cb(src ? { video: src } : {}); } catch (e) { return cb({}); } }
      try { const w = shareWin && gameWins.get(shareWin); if (!w || w.isDestroyed()) return cb({});
        const id = w.getMediaSourceId(), src = (await desktopCapturer.getSources({ types: ['window'] })).find(x => x.id === id);
        cb(src ? { video: src } : {}); } catch (e) { cb({}); }
    });
    if (Object.values(installedNow()).some(v => v.type === 'bf-launcher')) fixBfShortcuts();   // leftover icon from older installs
    makeTray();
    // like Steam: on start, bring Premium Games up to date first (download, restart), then do what was asked
    let argv = process.argv;
    try { const p = JSON.parse(fs.readFileSync(PENDING, 'utf8')); fs.rmSync(PENDING, { force: true }); if (Date.now() - p.at < 300000) argv = p.argv; } catch (e) {}
    if (app.isPackaged && await startupUpdate(argv)) return;
    updLog('started (' + process.execPath + ')'); setTimeout(() => { try { if (!quitting) fs.rmSync(UPDATING, { force: true }); } catch (e) {} }, 15000);
    handleArgv(argv, true);
    // start with Windows, quietly in the tray (like Steam)
    for (const f of [() => applyStartup(), () => app.isPackaged && backgroundUpdates(), startKeeper, selfPlace, startAutoUpdates]) try { f(); } catch (e) { try { fs.appendFileSync(path.join(app.getPath('userData'), 'keeper.log'), new Date().toISOString() + ' start: ' + (e && e.stack || e) + '\n'); } catch (_) {} }
  });
  app.on('window-all-closed', () => { if (!tray) app.quit(); });   // otherwise keep running in the tray
  app.on('before-quit', () => { quitting = true; if (padProc) { try { padProc.kill(); } catch (e) {} } for (const k of [...running.keys()]) if (!gameWins.has(k)) { const r = running.get(k); addPlaytime(r, Date.now() - r.since); } });
}
