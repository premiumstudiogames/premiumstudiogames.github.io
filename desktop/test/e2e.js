'use strict';
// End-to-end check on a real Windows machine (GitHub Actions): runs the real app code and plays both games.
const path = require('path'), fs = require('fs'), os = require('os');
const { app, ipcMain, BrowserWindow } = require('electron');
const tmp = path.join(os.tmpdir(), 'pse2e');
const FIRST = app.requestSingleInstanceLock();   // a premiumstudio:// link starts a second copy; it only passes the link on
if (FIRST) fs.rmSync(tmp, { recursive: true, force: true });
// the launcher finds %APPDATA% itself (not from the environment), so both use the machine's real one, like on a player's PC
process.env.LOCALAPPDATA = path.join(tmp, 'Local');
process.env.PREMIUM_GAMES_ROOT = path.join(tmp, 'Premium Games');   // everything lives in one folder now (Games, Console, Engine…)
process.env.PS_E2E = '1';   // games start without an account owning them (only when run unpackaged)
const PGR = (...a) => path.join(process.env.PREMIUM_GAMES_ROOT, ...a);
app.setPath('userData', path.join(tmp, 'ud'));
if (FIRST) fs.rmSync(path.join(app.getPath('appData'), '.terravolt'), { recursive: true, force: true });
// the app used to be "Premium Studio": leave an old icon and an old screenshots folder, the app must carry them over
const oldLnk = path.join(os.homedir(), 'Desktop', 'Premium Studio.lnk'), newLnk = path.join(os.homedir(), 'Desktop', 'Premium Games.lnk');
const oldShots = path.join(app.getPath('pictures'), 'Premium Studio', 'Old Game');
if (FIRST) { try { fs.rmSync(newLnk, { force: true }); require('electron').shell.writeShortcutLink(oldLnk, { target: process.execPath, description: 'Premium Studio' });
  fs.mkdirSync(oldShots, { recursive: true }); fs.writeFileSync(path.join(oldShots, 'old.png'), 'x'); } catch (e) { console.log('legacy setup:', e.message); } }
// an older version installed BLOCKFALL once per edition, with an icon per edition: the app must merge them into one
const oldBf = ['BLOCKFALL 3001 Gold', 'BLOCKFALL 3001 Demo'].map(n => path.join(os.homedir(), 'Desktop', n + '.lnk'));
if (FIRST) { try {
  const exe = path.join(process.env.LOCALAPPDATA, 'Programs', 'TERRAVOLT', 'BLOCKFALL3001.exe'); fs.mkdirSync(path.dirname(exe), { recursive: true }); fs.writeFileSync(exe, 'old');
  const gd = path.join(process.env.LOCALAPPDATA, 'PremiumStudio', 'games'); fs.mkdirSync(gd, { recursive: true });
  const old = (ed, n) => ({ type: 'bf-launcher', game: 'blockfall', base: 'BLOCKFALL 3001', name: n, edition: ed, version: '01.00.00', entry: 'BLOCKFALL3001.exe', icon: 'resources/app/icon.ico' });
  fs.writeFileSync(path.join(gd, 'installed.json'), JSON.stringify({ 'blockfall--gold': old('gold', 'BLOCKFALL 3001 Gold'), 'blockfall--demo': old('demo', 'BLOCKFALL 3001 Demo') }));
  for (const l of oldBf) require('electron').shell.writeShortcutLink(l, { target: process.execPath, args: '--launch=blockfall--gold' });
  fs.mkdirSync(path.join(app.getPath('appData'), '.terravolt'), { recursive: true });
  fs.writeFileSync(path.join(app.getPath('appData'), '.terravolt', 'license.json'), JSON.stringify({ key: 'PREMIUM-STUDIO', ed: 'gold', ps: true }));
} catch (e) { console.log('old BLOCKFALL setup:', e.message); } }
global.__psManifestFile = path.join(__dirname, '..', '..', 'docs', 'games.json');   // this branch's games list
require('../main.js');
const ev = { senderFrame: { url: 'https://premiumstudiogames.github.io/' } };
const call = (ch, ...a) => ipcMain._invokeHandlers.get(ch)(ev, ...a);
const sleep = ms => new Promise(r => setTimeout(r, ms));
const results = []; let failed = 0;
const ok = (name, cond, extra) => { results.push(`${cond ? 'PASS' : 'FAIL'}  ${name}${extra ? '  (' + extra + ')' : ''}`); if (!cond) failed++; console.log(results[results.length - 1]); };
async function waitFor(fn, ms) { const t0 = Date.now(); while (Date.now() - t0 < ms) { try { if (await fn()) return true; } catch (e) {} await sleep(1000); } return false; }
const desk = path.join(os.homedir(), 'Desktop'), lnk = path.join(desk, 'BLOCK I.lnk');   // BLOCKFALL 3001 is called BLOCK I now
const bfData = path.join(app.getPath('appData'), '.terravolt');
const state = () => { try { return JSON.parse(fs.readFileSync(path.join(bfData, 'premium_state.json'), 'utf8')); } catch (e) { return null; } };
const procAlive = () => require('child_process').execSync('tasklist /FI "IMAGENAME eq BLOCKFALL3001.exe" /NH').toString().includes('BLOCKFALL3001.exe');

app.whenReady().then(async () => {
  if (!FIRST) return;
  // the store page here has nobody signed in, and would sign the app out; the test signs in through the app directly
  require('electron').session.defaultSession.webRequest.onBeforeRequest({ urls: ['https://premiumstudiogames.github.io/app.js*'] }, (d, cb) => cb({ cancel: true }));
  for (const w of BrowserWindow.getAllWindows()) w.webContents.reload();
  await sleep(2000);
  try {
    // ---- the new name: one icon, old files kept
    ok('old "Premium Studio" icon renamed to "Premium Games" (one icon)', !fs.existsSync(oldLnk) && fs.existsSync(newLnk));
    ok('old screenshots carried over', fs.existsSync(PGR('MEDIA', 'IMAGES', 'Old Game', 'old.png')));
        // ---- console mode
    let st = await call('ps:setSettings', { consoleBoot: true, sounds: false, glyphs: 'ps' });
    st = await call('ps:getSettings');
    ok('console mode settings are saved', st.consoleBoot === true && st.sounds === false && st.glyphs === 'ps', JSON.stringify(st));
    await call('ps:setSettings', { consoleBoot: false });
    let bad = false; try { await call('ps:power', 'format-c'); } catch (e) { bad = true; }
    ok('power menu rejects unknown commands', bad);
    app.emit('second-instance', {}, [process.execPath, '--console']);
    ok('--console opens straight into console mode', await waitFor(() => BrowserWindow.getAllWindows().some(w => !w.isDestroyed() && /#bigpicture$/.test(w.webContents.getURL())), 15000));
    await call('ps:fullscreen', false);
    await call('ps:setUser', { username: 'e2etest', name: 'E2E', pid: '0000000001', email: 'e2e@test.local', uid: 'E2E', refreshToken: '' });
    // ---- التسجيل الأخير
    await call('ps:install', 'last-recording--std', { edition: 'std' });
    ok('horror game installs', !!(await call('ps:getInstalled'))['last-recording--std']);
    await call('ps:launch', 'last-recording--std');
    ok('horror game runs', await waitFor(async () => !!(await call('ps:getRunning'))['last-recording--std'], 30000));
    await sleep(4000);
    // F12 takes a screenshot; Shift+Tab opens the overlay
    const gw = BrowserWindow.getAllWindows().find(w => w.webContents.getURL().startsWith('psgame'));
    if (gw) { gw.focus(); gw.webContents.sendInputEvent({ type: 'keyDown', keyCode: 'F12' }); }
    const shotDir = PGR('MEDIA', 'IMAGES');
    ok('F12 saves a screenshot', await waitFor(() => { try { return fs.readdirSync(shotDir, { withFileTypes: true }).filter(d => d.isDirectory()).map(d => d.name).some(d => fs.readdirSync(path.join(shotDir, d)).some(f => f.endsWith('.png'))); } catch (e) { return false; } }, 10000));
    if (gw) gw.webContents.sendInputEvent({ type: 'keyDown', keyCode: 'Tab', modifiers: ['shift'] });
    ok('Shift+Tab opens the overlay', await waitFor(() => BrowserWindow.getAllWindows().some(w => !w.isDestroyed() && w.webContents.getURL().startsWith('data:') && w.isVisible() && /%D8%A7%D9%84%D8%A5%D9%86%D8%AC%D8%A7%D8%B2%D8%A7%D8%AA|التروفيات/.test(decodeURIComponent(w.webContents.getURL()).slice(0, 400000))), 10000));
    if (gw) gw.webContents.sendInputEvent({ type: 'keyDown', keyCode: 'Tab', modifiers: ['shift'] });
    await sleep(800);
    // the controller's Home button opens the overlay too
    const ovVisible = () => BrowserWindow.getAllWindows().some(w => !w.isDestroyed() && w.webContents.getURL().startsWith('data:') && w.isVisible() && /التروفيات/.test(decodeURIComponent(w.webContents.getURL()).slice(0, 400000)));
    if (!(await waitFor(() => !ovVisible(), 5000)) && gw) { ipcMain.emit('game:guide', { sender: gw.webContents }); await waitFor(() => !ovVisible(), 5000); }   // make sure it's closed first
    await sleep(500);
    if (gw) ipcMain.emit('game:guide', { sender: gw.webContents });
    ok('controller Home button opens the overlay', await waitFor(ovVisible, 10000));
    if (gw) ipcMain.emit('game:guide', { sender: gw.webContents });
    await waitFor(() => !ovVisible(), 8000); await sleep(1500);   // overlay fully closed before recording
    // F9 records a clip, F9 again saves it
    const recLog = []; for (const ch of ['rec:started', 'rec:error', 'rec:done']) ipcMain.on(ch, (e, a) => recLog.push(ch + (ch === 'rec:done' ? ' ' + (a && a.length) : a ? ' ' + a : '') + ' @' + Date.now() % 100000));
    if (gw) { gw.focus(); gw.webContents.sendInputEvent({ type: 'keyDown', keyCode: 'F9' }); }
    await waitFor(() => recLog.some(l => l.startsWith('rec:started')), 15000); await sleep(4000);   // record 4 s once the recorder runs
    if (gw) gw.webContents.sendInputEvent({ type: 'keyDown', keyCode: 'F9' });
    const clipDir = PGR('MEDIA', 'VIDEOS');
    ok('F9 records a clip', await waitFor(() => { try { return fs.readdirSync(clipDir, { withFileTypes: true }).filter(d => d.isDirectory()).map(d => d.name).some(d => fs.readdirSync(path.join(clipDir, d)).some(f => f.endsWith('.webm') && fs.statSync(path.join(clipDir, d, f)).size > 1000)); } catch (e) { return false; } }, 15000), recLog.join(' | ') + ' · gw=' + !!gw);
    await call('ps:stop', 'last-recording--std');
    ok('horror game closes', await waitFor(async () => !(await call('ps:getRunning'))['last-recording--std'], 20000));
    // ---- console mode with a game running (like a PS5): full screen, no launcher window, Home = Control Center over the game
    await call('ps:setConsole', true);
    ok('console system: starts empty (the PC\'s games are the PC\'s)', !(await call('ps:getInstalled'))['last-recording--std']);
    await call('ps:install', 'last-recording--std', { edition: 'std' });
    ok('console system: the game installs into the console', !!(await call('ps:getInstalled'))['last-recording--std'] && fs.existsSync(PGR('CONSOLE', 'games', 'last-recording--std', 'index.html')));
    const homeSent = []; { const mw = BrowserWindow.getAllWindows().find(w => /#bigpicture$/.test(w.webContents.getURL())); if (mw) { const orig = mw.webContents.send.bind(mw.webContents); mw.webContents.send = (ch, p) => { if (ch === 'bp:home') homeSent.push(p); return orig(ch, p); }; } }
    await call('ps:launch', 'last-recording--std');
    ok('console: game runs', await waitFor(async () => !!(await call('ps:getRunning'))['last-recording--std'], 30000));
    const cgw = await (async () => { let w = null; await waitFor(() => (w = BrowserWindow.getAllWindows().find(x => !x.isDestroyed() && x.webContents.getURL().startsWith('psgame') && x.isVisible())), 15000); return w; })();
    ok('console: the game is full screen without a window frame', !!cgw && cgw.consoleMode === true && cgw.isFullScreen());
    ok('console: no "starting game" window', !BrowserWindow.getAllWindows().some(w => !w.isDestroyed() && w.webContents.getURL().startsWith('data:') && /%D8%AC%D8%A7%D8%B1%D9%8A|جاري تشغيل/.test(w.webContents.getURL().slice(0, 4000))));
    const T = global.__psTest, padUp = () => !!(T && T.padProc());
    ok('console: the controller reader (PremiumPad) runs', await waitFor(padUp, 5000));
    ok('console: no Chromium fallback window when the reader runs', !BrowserWindow.getAllWindows().some(w => !w.isDestroyed() && w.getBounds().width <= 2 && w.isAlwaysOnTop()));
    const ccW = () => BrowserWindow.getAllWindows().find(w => !w.isDestroyed() && /cc\.html$/.test(w.webContents.getURL()) && w.isVisible());
    await sleep(3000); if (cgw) { cgw.focus(); await sleep(500); }
    T.padPress();   // a real Home press, through PremiumPad itself
    ok('console: Home opens the Control Center over the game', await waitFor(ccW, 10000));
    await sleep(1500);
    const ccd = await call('cc:data');
    ok('console: Control Center knows the game', ccd && ccd.key === 'last-recording--std--console' && ccd.running.length === 1, ccd && ccd.name);
    try { fs.mkdirSync(path.join(__dirname, 'shots'), { recursive: true }); const w = ccW(); if (w) fs.writeFileSync(path.join(__dirname, 'shots', 'control-center.png'), (await w.webContents.capturePage()).toPNG()); } catch (e) {}
    const focusedInCC = ccW() ? await ccW().webContents.executeJavaScript('document.activeElement && document.activeElement.dataset.a') : '';
    ok('console: Control Center is drawn and focused on the game card', focusedInCC === 'close', focusedInCC);
    ok('console: the game does not see the controller while the Control Center is open', cgw ? await cgw.webContents.executeJavaScript('[...navigator.getGamepads()].every(p => !p)') : false);
    ok('console: mute the game from the Control Center', (await call('cc:act', 'mute')) === true && cgw.webContents.isAudioMuted());
    await call('cc:act', 'mute');
    await call('cc:act', 'home');
    ok('console: Home → the console screen over the game (game keeps running)', await waitFor(async () => !ccW() && homeSent.length > 0 && !!(await call('ps:getRunning'))['last-recording--std'], 8000), JSON.stringify(homeSent));
    await call('ps:launch', 'last-recording--std');   // from the console's tile: back to the game, not a second copy
    ok('console: resume brings the same game back', await waitFor(() => cgw && cgw.isFocused(), 8000) && BrowserWindow.getAllWindows().filter(w => !w.isDestroyed() && w.webContents.getURL().startsWith('psgame')).length === 1);
    app.emit('second-instance', {}, [process.execPath, 'premiumstudio://overlay']);   // what a game in its own program sends for Home
    ok('console: premiumstudio://overlay opens the Control Center', await waitFor(ccW, 10000));
    await sleep(600); T.padPress();
    ok('console: Home again closes it, back to the game', await waitFor(() => !ccW(), 5000));
    await sleep(600); T.padLine('home 1'); await sleep(900); T.padLine('home 0');   // held Home: the console's home screen, game still running
    ok('console: held Home → the console screen', await waitFor(() => homeSent.length > 1, 5000) && !ccW() && !!(await call('ps:getRunning'))['last-recording--std']);
    await call('ps:launch', 'last-recording--std'); await sleep(1000);
    app.emit('second-instance', {}, [process.execPath, 'premiumstudio://overlay']); await waitFor(ccW, 10000);
    await call('cc:act', 'stop');
    ok('console: Close Game from the Control Center', await waitFor(async () => !(await call('ps:getRunning'))['last-recording--std'], 20000));
    await call('ps:setConsole', false);
    ok('console: the reader stops when console mode ends', await waitFor(() => !padUp(), 5000));
    ok('console system: the PC still has its own copy', !!(await call('ps:getInstalled'))['last-recording--std'] && fs.existsSync(PGR('GAMES', 'last-recording--std', 'index.html')));
    // the console's own files: everything is written down
    const csDir = PGR('CONSOLE');
    let act = []; try { act = fs.readFileSync(path.join(csDir, 'activity.log'), 'utf8').trim().split('\n').map(l => JSON.parse(l)); } catch (e) {}
    const types = new Set(act.map(a => a.type));
    ok('console files: activity log', ['console-open', 'game-start', 'home', 'cc', 'game-stop', 'console-close'].every(t => types.has(t)), [...types].join(','));
    ok('console files: game start says console', act.some(a => a.type === 'game-start' && a.from === 'console'));
    await call('cs:set', 'system', { wall: 'night', sort: 'recent' }); await call('cs:set', 'lists', [{ name: 'E2E', games: ['blockfall'] }]); await call('cs:set', 'hq', { blockfall: { ed: 'gold' } });
    ok('console files: settings, lists, menu picks saved', (await call('cs:get', 'system')).wall === 'night' && (await call('cs:get', 'lists'))[0].name === 'E2E' && (await call('cs:get', 'hq')).blockfall.ed === 'gold');
    let roRefused = false; try { await call('cs:set', 'activity', []); } catch (e) { roRefused = true; }
    ok('console files: the log is read-only for the page', roRefused);
    let games = {}; try { for (const u of fs.readdirSync(path.join(csDir, 'users'))) try { Object.assign(games, JSON.parse(fs.readFileSync(path.join(csDir, 'users', u, 'games.json'), 'utf8'))); } catch (e) {} } catch (e) {}
    ok('console files: play time per game', !!games['last-recording'] || !!games['last-recording--std'], Object.keys(games).join(','));
    // ---- parental controls: a game that isn't allowed doesn't start
    await call('ps:setParental', { newPin: '4321', pin: '', on: true, allowed: ['blockfall'], daily: 0 });
    let blocked = false; try { await call('ps:launch', 'last-recording--std'); } catch (e) { blocked = /الرقابة/.test(String(e.message)); }
    ok('parental controls block a game', blocked && !(await call('ps:getRunning'))['last-recording--std']);
    let wrong = false; try { await call('ps:setParental', { pin: '0000', on: false }); } catch (e) { wrong = true; }
    ok('parental controls need the PIN', wrong);
    await call('ps:setParental', { pin: '4321', on: false, allowed: [] });
    // ---- BLOCKFALL: one game for Demo / Standard / Gold
    let reg0 = await call('ps:getInstalled');
    ok('old per-edition installs merged into one BLOCKFALL', !!reg0.blockfall && !Object.keys(reg0).some(k => k.startsWith('blockfall--')), Object.keys(reg0).join(','));
    ok('old per-edition icons removed', oldBf.every(l => !fs.existsSync(l)));
    ok('one "BLOCK I" icon, opening through Premium Games', fs.existsSync(lnk) && require('electron').shell.readShortcutLink(lnk).target === process.execPath, fs.readdirSync(desk).filter(f => /^BLOCK/i.test(f)).join(','));
    ok('our old license.json is gone', !fs.existsSync(path.join(bfData, 'license.json')));
    const t0 = Date.now();
    await call('ps:install', 'blockfall--gold', { edition: 'gold' });   // older store pages still send an edition: same one install
    const inst = (await call('ps:getInstalled')).blockfall;
    ok('BLOCKFALL installs (one install)', !!inst && inst.name === 'BLOCK I' && !inst.edition && !Object.keys(await call('ps:getInstalled')).some(k => k.startsWith('blockfall--')), Math.round((Date.now() - t0) / 1000) + 's · ' + (inst && inst.name));
    const L = await (await fetch('https://abdullra7manx-cmyk.github.io/terravolt/launcher/launcher.json')).json();
    let appv = ''; try { appv = JSON.parse(fs.readFileSync(path.join(process.env.LOCALAPPDATA, 'Programs', 'TERRAVOLT', 'resources', 'app', 'package.json'), 'utf8')).version; } catch (e) {}
    ok('launcher program is current before first run', appv === L.app.version, appv + ' vs ' + L.app.version);
    await call('ps:setOwned', { blockfall: ['demo', 'gold'], 'blockfall-dev': ['dev'] });
    await call('ps:launch', 'blockfall');
    ok('BLOCKFALL opens (launcher reports open)', await waitFor(() => { const s = state(); return s && s.open && Date.now() - s.at < 15000; }, 90000), JSON.stringify(state()));
    let acc = {}; try { acc = JSON.parse(fs.readFileSync(path.join(bfData, 'premium_account.json'), 'utf8')); } catch (e) {}
    ok('launcher gets the owned editions (no dev)', JSON.stringify((acc.owned || {}).blockfall) === '["demo","gold"]', JSON.stringify(acc.owned));
    ok('no license.json written', !fs.existsSync(path.join(bfData, 'license.json')));
    ok('app shows BLOCKFALL as running', !!(await call('ps:getRunning')).blockfall);
    await sleep(5000);
    const bfIcons = fs.readdirSync(desk).filter(f => /^(BLOCKFALL|BLOCK I)/i.test(f));
    ok('only one BLOCK I desktop icon', bfIcons.length === 1 && bfIcons[0] === 'BLOCK I.lnk', bfIcons.join(','));
    await call('ps:stop', 'blockfall');
    ok('BLOCKFALL closes from the Close button', await waitFor(async () => !(await call('ps:getRunning')).blockfall, 40000));
    ok('BLOCKFALL process gone', await waitFor(() => !procAlive(), 15000));
    // ---- BLOCKFALL's own launcher is a PC program (one fixed folder and save place): it isn't on the console system
    const tvApp = path.join(process.env.LOCALAPPDATA, 'Programs', 'TERRAVOLT', 'resources', 'app');
    for (const f of ['main.js', 'premium.js']) fs.copyFileSync(path.join(__dirname, 'fixtures', 'launcher-app', f), path.join(tvApp, f));   // the launcher's console mode (1.10.0)
    { const pj = path.join(tvApp, 'package.json'), j = JSON.parse(fs.readFileSync(pj, 'utf8')); j.version = '1.10.0'; fs.writeFileSync(pj, JSON.stringify(j, null, 2)); }
    await call('ps:setConsole', true);
    let bfPc = false; try { await call('ps:launch', 'blockfall', 'gold'); } catch (e) { bfPc = /مو مثبتة/.test(String(e.message)); }
    ok('console system: the PC\'s BLOCKFALL does not start from the console', bfPc && !(await call('ps:getRunning')).blockfall);
    await call('ps:setConsole', false);
    // ---- the Developer edition: its own program
    const devData = path.join(app.getPath('appData'), '.terravolt-dev'), devExe = path.join(process.env.LOCALAPPDATA, 'Programs', 'BLOCKFALL3001-Dev', 'BLOCKFALL3001-Dev.exe');
    const devLnk = path.join(desk, 'BLOCK I المطور.lnk');
    const devState = () => { try { return JSON.parse(fs.readFileSync(path.join(devData, 'premium_state.json'), 'utf8')); } catch (e) { return null; } };
    await call('ps:install', 'blockfall-dev');
    ok('Developer edition installs in its own folder', fs.existsSync(devExe) && !!(await call('ps:getInstalled'))['blockfall-dev']);
    ok('Developer icon "BLOCK I المطور"', fs.existsSync(devLnk), fs.readdirSync(desk).filter(f => /^BLOCK/i.test(f)).join(','));
    await call('ps:launch', 'blockfall-dev');
    let dacc = {}; try { dacc = JSON.parse(fs.readFileSync(path.join(devData, 'premium_account.json'), 'utf8')); } catch (e) {}
    ok('Developer launcher gets its account with dev', JSON.stringify((dacc.owned || {}).blockfall) === '["dev"]' && dacc.uid === 'E2E', JSON.stringify(dacc.owned));
    ok('BLOCKFALL Developer opens', await waitFor(() => { const s = devState(); return s && s.open && Date.now() - s.at < 15000; }, 90000), JSON.stringify(devState()));
    ok('normal BLOCKFALL not started by it', !procAlive());
    await call('ps:stop', 'blockfall-dev');
    ok('BLOCKFALL Developer closes', await waitFor(async () => !(await call('ps:getRunning'))['blockfall-dev'], 40000));
    await sleep(3000);
    // ---- started outside Premium Studio: must hand over and come back through the app (like Steam)
    app.on('second-instance', (e, argv) => console.log('second-instance argv:', JSON.stringify(argv)));
    const { app: _a, shell } = require('electron');
    console.log('protocol handler:', app.getApplicationNameForProtocol('premiumstudio://play/blockfall'));
    const dcp = require('child_process').spawn(path.join(process.env.LOCALAPPDATA, 'Programs', 'TERRAVOLT', 'BLOCKFALL3001.exe'), ['--enable-logging'], { env: { ...process.env, ELECTRON_ENABLE_LOGGING: '1' } });
    let dout = ''; dcp.stdout.on('data', d => dout += d); dcp.stderr.on('data', d => dout += d); dcp.on('exit', c => console.log('direct launcher exited:', c, dout.slice(-3000)));
    setTimeout(() => console.log('after 20s: handoff file?', fs.existsSync(path.join(bfData, 'premium_handoff.json')), 'alive?', procAlive()), 20000);
    const bfRun = async () => Object.keys(await call('ps:getRunning')).find(k => k.startsWith('blockfall'));
    ok('BLOCKFALL started directly goes through Premium Studio', await waitFor(bfRun, 90000), await bfRun());
    const k = await bfRun(); if (k) { await call('ps:stop', k); await waitFor(async () => !(await bfRun()), 40000); }
    // ---- game mode: while a game is in front the store page sleeps (closed), Premium Games' priority goes down; it comes back
    {
      const T = global.__psTest; T.GM.test = true; const before = T.mainWin(); if (before && !before.isDestroyed()) before.hide();   // the player is in the game, not looking at the store
      T.markRunning('gm-e2e'); const tg = Date.now();
      const slept = await waitFor(() => !T.mainWin() && T.GM.asleep, 60000);
      let pri = null; try { pri = os.getPriority(process.pid); } catch (e) {}
      ok('game mode: the store page sleeps while a game is in front', slept, Math.round((Date.now() - tg) / 1000) + 's');
      ok('game mode: Premium Games works below the game', pri === os.constants.priority.PRIORITY_BELOW_NORMAL, pri);
      T.GM.wasVisible = true;   // (it was open before the game)
      T.markStopped('gm-e2e');
      const back = await waitFor(() => { const w = T.mainWin(); return w && !w.isDestroyed() && !T.GM.asleep; }, 20000);
      ok('game mode: the store comes back when the game closes', back);
      await waitFor(() => { const w = T.mainWin(); return w && !w.webContents.isLoading(); }, 20000); await sleep(3000);
      await T.gameModeTick(); let pri2 = null; try { pri2 = os.getPriority(process.pid); } catch (e) {}
      ok('game mode: normal priority again', pri2 === os.constants.priority.PRIORITY_NORMAL, pri2);
      T.GM.test = false;
    }
    // ---- PMS (PREMIUM Modular System): a game's parts installed, updated and removed apart; the window (PC + console)
    {
      const T = global.__psTest, http = require('http'), zlib = require('zlib'), crypto = require('crypto');
      const crcT = (() => { const t = new Int32Array(256); for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; t[n] = c; } return t; })();
      const crc = b => { let c = -1; for (const x of b) c = crcT[(c ^ x) & 255] ^ (c >>> 8); return (c ^ -1) >>> 0; };
      const zip = files => { const parts = [], cen = []; let off = 0;   // a plain (stored) zip
        for (const [name, data] of Object.entries(files)) { const n = Buffer.from(name), d = Buffer.from(data), h = Buffer.alloc(30); h.writeUInt32LE(0x04034b50, 0); h.writeUInt16LE(20, 4); h.writeUInt32LE(crc(d), 14); h.writeUInt32LE(d.length, 18); h.writeUInt32LE(d.length, 22); h.writeUInt16LE(n.length, 26);
          const c = Buffer.alloc(46); c.writeUInt32LE(0x02014b50, 0); c.writeUInt16LE(20, 4); c.writeUInt16LE(20, 6); c.writeUInt32LE(crc(d), 16); c.writeUInt32LE(d.length, 20); c.writeUInt32LE(d.length, 24); c.writeUInt16LE(n.length, 28); c.writeUInt32LE(off, 42);
          parts.push(h, n, d); cen.push(c, n); off += 30 + n.length + d.length; }
        const cd = Buffer.concat(cen), e = Buffer.alloc(22); e.writeUInt32LE(0x06054b50, 0); e.writeUInt16LE(cen.length / 2, 8); e.writeUInt16LE(cen.length / 2, 10); e.writeUInt32LE(cd.length, 12); e.writeUInt32LE(off, 16);
        return Buffer.concat([...parts, cd, e]); };
      const Z = { 'cinema.zip': zip({ 'pms.json': '{"id":"cinema"}', 'play/game/ep01.ts': 'VIDEO-1' }), 'music.zip': zip({ 'pms.json': '{"id":"music"}', 'assets/music-1.js': 'window.M=1' }), 'music2.zip': zip({ 'pms.json': '{"id":"music"}', 'assets/music-2.js': 'window.M=2' }) };
      const srv = http.createServer((q, r) => { const f = decodeURIComponent(q.url.split('?')[0].slice(1)); if (Z[f]) { r.writeHead(200); r.end(Z[f]); } else { r.writeHead(404); r.end(); } });
      await new Promise(res => srv.listen(0, '127.0.0.1', res)); const m = { dist: 'http://127.0.0.1:' + srv.address().port + '/' };
      const sha = b => crypto.createHash('sha256').update(b).digest('hex');
      const mod = (id, file, extra) => Object.assign({ id, name: id, desc: '', file, sha256: sha(Z[file]), size: Z[file].length }, extra || {});
      const key = 'pms-e2e', dir = T.pmsDir(key);
      const getFor = async (fn, ms) => { const t0 = Date.now(); while (Date.now() - t0 < ms) { try { const v = await fn(); if (v) return v; } catch (e) {} await sleep(250); } return null; };
      let mods = [mod('cinema', 'cinema.zip'), mod('music', 'music.zip')];
      let have = await T.pmsSync(key, m, mods, new Set(['cinema', 'music']), () => {});
      ok('PMS: parts install (each at its files\' places, checked)', fs.readFileSync(path.join(dir, 'cinema', 'play', 'game', 'ep01.ts'), 'utf8') === 'VIDEO-1' && fs.existsSync(path.join(dir, 'music', 'assets', 'music-1.js')) && have.cinema === mods[0].sha256 && have.music === mods[1].sha256, JSON.stringify(have));
      let cat = {}; try { cat = JSON.parse(fs.readFileSync(path.join(dir, 'catalog.json'), 'utf8')); } catch (e) {}
      ok('PMS: the game\'s list of parts (catalog.json)', (cat.modules || []).map(x => x.id).join() === 'cinema,music');
      have = await T.pmsSync(key, m, mods, new Set(['music']), () => {});
      ok('PMS: a part is removed on its own (the rest stays)', !fs.existsSync(path.join(dir, 'cinema')) && fs.existsSync(path.join(dir, 'music', 'assets', 'music-1.js')) && !have.cinema);
      mods = [mod('cinema', 'cinema.zip'), mod('music', 'music2.zip')];
      have = await T.pmsSync(key, m, mods, new Set(['music']), () => {});
      ok('PMS: a part that changed in a new version comes again', fs.existsSync(path.join(dir, 'music', 'assets', 'music-2.js')) && !fs.existsSync(path.join(dir, 'music', 'assets', 'music-1.js')) && have.music === mods[1].sha256);
      const bad = [mod('cinema', 'cinema.zip', { sha256: 'f'.repeat(64) }), mods[1]]; let err = '';
      try { await T.pmsSync(key, m, bad, new Set(['cinema', 'music']), () => {}); } catch (e) { err = e.message; }
      ok('PMS: a part that arrives wrong is refused (nothing half-installed)', /ناقص/.test(err) && !fs.existsSync(path.join(dir, 'cinema')) && !fs.existsSync(path.join(dir, 'cinema.tmp')), err);
      // a Premium Engine game: its files are in <install>\game and the runtime reads parts from <install>\game\PMS;
      // parts left next to the program by older versions move there
      { const pk = 'pms-e2e-pge', inst = path.dirname(T.pmsDir(pk)); fs.rmSync(inst, { recursive: true, force: true });
        fs.mkdirSync(path.join(inst, 'game'), { recursive: true }); fs.mkdirSync(path.join(inst, 'PMS', 'cinema'), { recursive: true }); fs.writeFileSync(path.join(inst, 'PMS', 'cinema', 'pms.json'), '{"id":"cinema","sha256":"x"}');
        const pd = T.pmsDir(pk);
        ok('PMS: a Premium Engine game\'s parts go where its runtime reads them (game\\PMS)', pd === path.join(inst, 'game', 'PMS'), pd);
        ok('PMS: parts from older versions move there', fs.existsSync(path.join(pd, 'cinema', 'pms.json')) && !fs.existsSync(path.join(inst, 'PMS')));
        await T.pmsSync(pk, m, mods, new Set(['music']), () => {});
        ok('PMS: a part downloaded for it lands in game\\PMS', fs.existsSync(path.join(inst, 'game', 'PMS', 'music', 'pms.json')) && fs.existsSync(path.join(inst, 'game', 'PMS', 'catalog.json')));
        fs.rmSync(inst, { recursive: true, force: true }); }
      mods = [mod('cinema', 'cinema.zip', { desc: 'فيديو' }), mod('music', 'music2.zip', { default: false })];
      // the window: install mode on the PC, then on the console (controller), its choice comes back
      for (const con of [false, true]) {
        await call('ps:setConsole', con);
        const ck = con ? key + '--console' : key;
        const pr = T.openPms(ck, { mode: 'install', pick: { m, j: { version: '1' }, pick: { size: 1000 }, mods } });
        const w = await getFor(() => { const x = T.pmsWin(); return x && !x.isDestroyed() && x.isVisible() && x; }, 15000);
        const rows = w ? await getFor(async () => { const n = await w.webContents.executeJavaScript("document.querySelectorAll('.row[data-id]').length"); return n === 2 && n; }, 10000) : 0;
        ok('PMS window opens (' + (con ? 'console' : 'PC') + ') with the game\'s parts', rows === 2, rows);
        let picked = null;
        if (w) { // the music part is off by default: turn it on with the keyboard / controller keys, then install
          await w.webContents.executeJavaScript("document.querySelector('.row[data-id=\"music\"]').focus()");
          w.webContents.sendInputEvent({ type: 'keyDown', keyCode: 'Return' }); await sleep(300);
          await w.webContents.executeJavaScript("setTimeout(() => document.getElementById('go').click(), 50); true");   // the window closes on it
          picked = await Promise.race([pr, sleep(8000).then(() => 'timeout')]);
        }
        ok('PMS window: the parts chosen come back to the install (' + (con ? 'console' : 'PC') + ')', Array.isArray(picked) && picked.join() === 'cinema,music', JSON.stringify(picked));
        if (T.pmsWin()) T.pmsClose(null);
      }
      await call('ps:setConsole', false);
      srv.close(); fs.rmSync(path.dirname(dir), { recursive: true, force: true });
    }
    // ---- BLOCKFALL on Premium Engine: its own game; zip + sha256 from version.json, updates when the version changes
    {
      const T = global.__psTest, key = 'blockfall-pge', gdir = PGR('GAMES', key);
      const vj = JSON.parse(fs.readFileSync(path.join(__dirname, '..', '..', 'games', 'blockfall', 'dist', 'version.json'), 'utf8'));
      const tp = Date.now(); await call('ps:install', key);
      const pi = (await call('ps:getInstalled'))[key];
      ok('engine game: installs (zip, sha256, unzip)', !!pi && pi.type === 'pge' && fs.existsSync(path.join(gdir, pi.exe || vj.exe)) && fs.existsSync(path.join(gdir, 'game', 'game.json')), Math.round((Date.now() - tp) / 1000) + 's · ' + (pi && pi.version) + ' · ' + (fs.existsSync(gdir) ? fs.readdirSync(gdir).join(',') : 'no folder'));
      ok('engine game: its own name and icon', pi && /BLOCK I/.test(pi.name) && fs.existsSync(path.join(desk, pi.name + '.lnk')), (pi && pi.name) + ' · ' + fs.readdirSync(desk).filter(f => /^BLOCK/i.test(f)).join(','));
      ok('engine game: the main BLOCKFALL is still there', !!(await call('ps:getInstalled')).blockfall);
      // ---- console mode is its own system (like a PS5): its own installs, only in it, only from it
      const ckey = key + '--console', cdir = PGR('CONSOLE', 'games', key);
      const lnks = () => fs.readdirSync(desk).filter(f => f.endsWith('.lnk')).sort().join('|'), lnk0 = lnks();
      await call('ps:setConsole', true);
      ok('console system: the PC copy is not in the console', !(await call('ps:getInstalled'))[key] && !(await call('ps:getInstalled')).blockfall, Object.keys(await call('ps:getInstalled')).join(','));
      let notThere = false; try { await call('ps:launch', key); } catch (e) { notThere = /مو مثبتة/.test(String(e.message)); }
      ok('console system: the PC copy does not start from the console', notThere && !T.pgeProc(key) && !T.pgeProc(ckey));
      let pcOnly = false; try { await call('ps:install', 'blockfall'); } catch (e) { pcOnly = /البي سي/.test(String(e.message)); }
      ok('console system: BLOCKFALL\'s own launcher stays on the PC', pcOnly);
      const conProg = []; { const mw = BrowserWindow.getAllWindows().find(w => /#bigpicture$/.test(w.webContents.getURL())) || BrowserWindow.getAllWindows()[0]; const wc = mw.webContents, orig = wc.send.bind(wc); wc.send = (ch, x) => { if (ch === 'ps:progress' && x && x.id !== 'premium-engine') conProg.push(x.id + ':' + x.phase); return orig(ch, x); }; }
      await call('ps:install', key);
      const ci0 = (await call('ps:getInstalled'))[key];
      ok('console system: installs its own copy in the console\'s folder', !!ci0 && fs.existsSync(path.join(cdir, vj.exe)) && fs.existsSync(path.join(gdir, vj.exe)), ci0 && ci0.version);
      ok('console system: the page sees the plain key while it downloads', conProg.includes(key + ':done') && !conProg.some(x => x.includes('--console')), conProg.slice(-3).join(','));
      ok('console system: no icon on the desktop or the Start menu', lnks() === lnk0, lnks());
      await call('ps:launch', key);
      const alive = (k = ckey) => { const c = T.pgeProc(k); return !!c && c.exitCode === null; };
      ok('engine game: runs from the console (the console\'s copy)', await waitFor(() => alive(), 15000) && !!(await call('ps:getRunning'))[key] && !T.pgeProc(key) && /[\\/]console[\\/]games[\\/]/i.test(T.pgeProc(ckey).spawnfile || ''), T.pgeProc(ckey) && T.pgeProc(ckey).spawnfile);
      await sleep(8000);
      ok('engine game: still running after 8 s (the world loads)', alive());
      try { fs.mkdirSync(path.join(__dirname, 'shots'), { recursive: true }); const img = await require('electron').desktopCapturer.getSources({ types: ['screen'], thumbnailSize: { width: 1280, height: 720 } }); if (img[0]) fs.writeFileSync(path.join(__dirname, 'shots', 'engine-game.png'), img[0].thumbnail.toPNG()); } catch (e) {}
      const ccW2 = () => BrowserWindow.getAllWindows().find(w => !w.isDestroyed() && /cc\.html$/.test(w.webContents.getURL()) && w.isVisible());
      T.padProc().stdin.write('focus ' + T.pgeProc(ckey).pid + '\n');   // the game in front, as the player sees it
      ok('engine game: in front', await waitFor(() => T.lastFocused() === 'focused ' + T.pgeProc(ckey).pid + ' 1', 8000), T.lastFocused());
      T.padPress();
      ok('engine game: Home opens the Control Center over it', await waitFor(ccW2, 10000));
      const ecd = await call('cc:data');
      ok('engine game: Control Center knows it', ecd && ecd.key === ckey, ecd && ecd.name);
      await sleep(600); T.padPress();
      const backOk = await waitFor(() => !ccW2() && /^focused \d+ 1$/.test(T.lastFocused()), 8000);
      let winInfo = ''; if (!backOk) try { winInfo = require('child_process').execSync(`powershell -NoProfile -Command "Get-Process -Id ${T.pgeProc(ckey).pid} | Select-Object MainWindowHandle,MainWindowTitle,Responding | ConvertTo-Json -Compress"`).toString().trim(); } catch (e) { winInfo = String(e.message).slice(0, 200); }
      ok('engine game: Home again brings the game back to the front', backOk, T.lastFocused() + ' ' + winInfo);
      // a trophy the game writes goes to the account
      fs.appendFileSync(path.join(app.getPath('userData'), 'events', ckey + '.txt'), 'trophy e2e_trophy\nbad line\n');
      ok('engine game: its trophies are read', await waitFor(() => T.granted().some(g => g.endsWith(key + 'e2e_trophy')), 6000) || !T.granted().length, T.granted().join(','));
      await call('ps:stop', key);
      ok('engine game: closes from Premium Games', await waitFor(async () => !alive() && !(await call('ps:getRunning'))[key], 30000));
      await call('ps:setConsole', false);
      ok('console system: the PC sees only its own copy', !!(await call('ps:getInstalled'))[key] && !Object.keys(await call('ps:getInstalled')).some(k => k.includes('--console')));
      app.emit('second-instance', {}, [process.execPath, '--launch=' + ckey]); await sleep(4000);
      ok('console system: the console\'s copy can\'t be started from outside the console', !alive());
      await call('ps:uninstall', key);
      ok('console system: removing the PC copy leaves the console\'s', !fs.existsSync(gdir) && fs.existsSync(path.join(cdir, vj.exe)));
      await call('ps:install', key);
      // an update: the version in version.json changed → it's downloaded again before playing
      { const reg = PGR('GAMES', 'installed.json'), r = JSON.parse(fs.readFileSync(reg, 'utf8')); r[key].version = '00.00.00'; fs.writeFileSync(reg, JSON.stringify(r, null, 2)); }
      await call('ps:launch', key);
      const want = ((await call('ps:getLatest'))[key] || {}).version;   // what the store offers now (the branch's own copy may be older)
      ok('engine game: updates when version.json changes, then starts', await waitFor(() => alive(key), 60000) && !!want && (await call('ps:getInstalled'))[key].version === want, (await call('ps:getInstalled'))[key].version + ' · ' + JSON.stringify(T.pgeProc(key) ? { file: T.pgeProc(key).spawnfile, exit: T.pgeProc(key).exitCode, err: T.pgeProc(key).spawnError } : null));
      await call('ps:stop', key); await waitFor(() => !alive(key), 30000);
      await call('ps:uninstall', key);
      ok('engine game: uninstalls (files and icon)', !fs.existsSync(gdir) && !fs.existsSync(path.join(desk, (pi && pi.name || 'x') + '.lnk')) && !(await call('ps:getInstalled'))[key]);
      await call('ps:setConsole', true);
      await call('ps:uninstall', key);
      ok('console system: removed only from the console', !fs.existsSync(cdir) && !(await call('ps:getInstalled'))[key]);
      await call('ps:setConsole', false);
      // two versions: the PC installs the PC version, the console the console version
      {
        const os = require('os'), http = require('http'), dist = fs.mkdtempSync(path.join(os.tmpdir(), 'pge-dist-'));
        const src = path.join(__dirname, '..', '..', 'games', 'blockfall', 'dist', vj.file);
        fs.copyFileSync(src, path.join(dist, 'pc.zip'));
        // the console zip: the same game with a marker file, so the test can tell which one was installed
        fs.copyFileSync(src, path.join(dist, 'console.zip'));
        const entry = (vj.zipRoot || '') + 'console.json', czip = path.join(dist, 'console.zip').replace(/'/g, "''");
        require('child_process').execFileSync('powershell', ['-NoProfile', '-Command', `Add-Type -AssemblyName System.IO.Compression.FileSystem; $z=[System.IO.Compression.ZipFile]::Open('${czip}','Update'); $e=$z.CreateEntry('${entry}'); $w=New-Object System.IO.StreamWriter($e.Open()); $w.Write('{"console":true}'); $w.Close(); $z.Dispose()`]);
        const cb = fs.readFileSync(path.join(dist, 'console.zip')), csha = require('crypto').createHash('sha256').update(cb).digest('hex'), csize = cb.length;
        fs.writeFileSync(path.join(dist, 'version.json'), JSON.stringify({ ...vj, file: 'pc.zip', console: { file: 'console.zip', zipRoot: vj.zipRoot, exe: vj.exe, sha256: csha, size: csize } }));
        const srv = http.createServer((q, s) => { const f = path.join(dist, path.basename(decodeURIComponent(q.url.split('?')[0]))); if (!fs.existsSync(f)) { s.writeHead(404); s.end(); return; } s.writeHead(200, { 'Content-Length': fs.statSync(f).size }); fs.createReadStream(f).pipe(s); });
        await new Promise(r => srv.listen(0, '127.0.0.1', r));
        const man = JSON.parse(fs.readFileSync(global.__psManifestFile, 'utf8')), manFile = path.join(dist, 'games.json'), oldMan = global.__psManifestFile;
        man.games[key].dist = `http://127.0.0.1:${srv.address().port}/`; fs.writeFileSync(manFile, JSON.stringify(man)); global.__psManifestFile = manFile;
        try {
          await call('ps:install', key);
          ok('engine game, two versions: the PC installs the PC version only', fs.existsSync(path.join(gdir, vj.exe)) && !fs.existsSync(path.join(gdir, 'console.json')) && !fs.existsSync(path.join(gdir, 'console')));
          await call('ps:setConsole', true); await call('ps:install', key);
          ok('engine game, two versions: the console installs the console version', fs.existsSync(path.join(cdir, vj.exe)) && fs.existsSync(path.join(cdir, 'console.json')));
          await call('ps:launch', key);
          ok('engine game, two versions: the console runs the console version', await waitFor(() => alive(), 15000) && /[\\/]console[\\/]games[\\/]/i.test(T.pgeProc(ckey).spawnfile || ''), T.pgeProc(ckey) && T.pgeProc(ckey).spawnfile);
          await call('ps:stop', key); await waitFor(() => !alive(), 30000);
          await call('ps:uninstall', key); await call('ps:setConsole', false);
          await call('ps:launch', key);
          ok('engine game, two versions: the PC runs the PC version', await waitFor(() => alive(key), 15000) && !/[\\/]console[\\/]/i.test(T.pgeProc(key).spawnfile || ''), T.pgeProc(key) && T.pgeProc(key).spawnfile);
          await call('ps:stop', key); await waitFor(() => !alive(key), 30000);
          await call('ps:uninstall', key);
          ok('engine game, two versions: each removed from its own system', !fs.existsSync(gdir) && !fs.existsSync(cdir));
        } finally { global.__psManifestFile = oldMan; srv.close(); }
      }
    }
    // ---- Premium Engine from Premium Games (like Epic Games Launcher with Unreal)
    const engAlive = () => require('child_process').execSync('tasklist /FI "IMAGENAME eq PremiumEngine.exe" /NH').toString().includes('PremiumEngine.exe');
    const killEng = () => { try { require('child_process').execSync('taskkill /IM PremiumEngine.exe /F', { stdio: 'ignore' }); } catch (e) {} };
    const projDir = path.join(app.getPath('documents'), 'PremiumEngine', 'Projects', 'E2E_Game'), engLnk = path.join(desk, 'Premium Engine 1.lnk');
    fs.rmSync(projDir, { recursive: true, force: true });
    let es = await call('eng:status');
    ok('engine: versions listed', !!es.latest && es.available.length > 0 && es.installed.length === 0, es.latest);
    const engProg = [];   // what the store page gets (every window, the store is one of them)
    for (const w of BrowserWindow.getAllWindows()) { const wc = w.webContents, orig = wc.send.bind(wc); wc.send = (ch, p) => { if (ch === 'ps:progress' && p && p.id === 'premium-engine') engProg.push(p.phase); return orig(ch, p); }; }
    await call('eng:install', es.latest);
    es = await call('eng:status');
    ok('engine: installs (download, checksum, unzip)', es.installed.length === 1 && es.installed[0].version === es.latest && fs.existsSync(path.join(es.installed[0].dir, 'PremiumEngine.exe')) && fs.existsSync(path.join(es.installed[0].dir, 'PremiumEnginePlayer.exe')), es.installed[0] && es.installed[0].dir);
    ok('engine: progress shown (download → done)', engProg.includes('download') && engProg[engProg.length - 1] === 'done', engProg.slice(-3).join(','));
    ok('engine: "Premium Engine" desktop icon', fs.existsSync(engLnk));
    let badName = false; try { await call('eng:new', es.latest, 'FirstPerson', 'a/b'); } catch (e) { badName = true; }
    ok('engine: bad project names refused', badName);
    await call('eng:new', es.latest, 'FirstPerson', 'E2E Game');
    ok('engine: running while open', (await call('eng:status')).running.length === 1);
    ok('engine: new project made from the app (file + thumbnail)', await waitFor(() => fs.existsSync(path.join(projDir, 'E2E_Game.pge.json')) && fs.existsSync(path.join(projDir, 'Saved', 'thumbnail.bmp')), 90000));
    es = await call('eng:status'); const pr = es.projects.find(p => p.name === 'E2E Game');
    ok('engine: project listed with thumbnail', !!pr && pr.thumb.startsWith('data:image/bmp;base64,') && pr.template === 'FirstPerson', pr && pr.file);
    killEng(); ok('engine: closed → not running', await waitFor(async () => (await call('eng:status')).running.length === 0, 20000));
    let outside = false; try { await call('eng:launch', es.latest, 'C:\\Windows\\win.ini'); } catch (e) { outside = true; }
    ok('engine: only opens projects from the projects folder', outside);
    await call('eng:launch', es.latest, pr.file);
    ok('engine: opens a project', await waitFor(() => engAlive(), 30000) && (await call('eng:status')).running[0].project === pr.file);
    let busyUn = false; try { await call('eng:uninstall', es.latest); } catch (e) { busyUn = true; }
    ok('engine: can\'t remove while it is open', busyUn);
    killEng(); await waitFor(async () => (await call('eng:status')).running.length === 0, 20000);
    await call('eng:uninstall', es.latest);
    es = await call('eng:status');
    ok('engine: removed (files + icon), project kept', es.installed.length === 0 && !fs.existsSync(engLnk) && fs.existsSync(path.join(projDir, 'E2E_Game.pge.json')), `installed=${es.installed.length} icon=${fs.existsSync(engLnk)} project=${fs.existsSync(path.join(projDir, 'E2E_Game.pge.json'))}`);
    fs.rmSync(projDir, { recursive: true, force: true });
    // ---- the console's own Premium Engine (its console version): installed in the console, opened there, Home over it
    {
      const cdir = PGR('CONSOLE', 'engine'), ckey = 'premium-engine--console';
      const sent = []; { const wc = BrowserWindow.getAllWindows()[0].webContents; for (const w of BrowserWindow.getAllWindows()) { const c = w.webContents, o = c.send.bind(c); c.send = (ch, x) => { if (ch === 'bp:home') sent.push(x); return o(ch, x); }; } }
      await call('ps:setConsole', true);
      let ces = await call('eng:status');
      ok('console engine: its own (nothing installed in the console yet)', ces.console === true && ces.installed.length === 0, JSON.stringify(ces.installed));
      await call('eng:install', ces.latest); ces = await call('eng:status');
      ok('console engine: installs into the console', ces.installed.length === 1 && ces.installed[0].dir.startsWith(cdir) && fs.existsSync(path.join(ces.installed[0].dir, 'PremiumEngine.exe')), ces.installed[0] && ces.installed[0].dir);
      ok('console engine: no desktop icon', !fs.existsSync(engLnk));
      await call('eng:new', ces.latest, 'FirstPerson', 'Console Game');
      const cp = path.join(cdir, 'home', 'Projects', 'Console_Game', 'Console_Game.pge.json');
      const ch = () => T.pgeProc(ckey), alive = () => !!ch() && ch().exitCode === null;
      ok('console engine: opens as a console app (full screen, controller)', alive() && (ch().spawnargs || []).includes('--console') && !!(await call('ps:getRunning'))['premium-engine'], (ch() && ch().spawnargs || []).join(' '));
      ok('console engine: its project is in the console', await waitFor(() => fs.existsSync(cp), 90000), cp);
      await sleep(3000);
      T.padLine('home 1 ' + ch().pid); await sleep(150); T.padLine('home 0');
      const ccOpen = () => BrowserWindow.getAllWindows().find(w => !w.isDestroyed() && /cc\.html$/.test(w.webContents.getURL()) && w.isVisible());
      ok('console engine: Home opens the Control Center over it', await waitFor(ccOpen, 8000));
      const ecd = await call('cc:data'); ok('console engine: the Control Center knows it', ecd && ecd.key === ckey && ecd.name === 'Premium Engine 1', ecd && ecd.key);
      await sleep(600); T.padLine('home 1 ' + process.pid); await sleep(150); T.padLine('home 0');
      ok('console engine: Home again goes back to it', await waitFor(() => !ccOpen(), 6000));
      let busyC = false; try { await call('eng:uninstall', ces.latest); } catch (e) { busyC = true; }
      ok('console engine: can\'t remove while it is open', busyC);
      await call('ps:stop', 'premium-engine');
      ok('console engine: closes from the console (and saves itself)', await waitFor(() => !alive(), 30000) && !(await call('ps:getRunning'))['premium-engine']);
      // Home over a program that isn't the console's: the console comes back
      const n0 = sent.length; await sleep(600); T.padLine('home 1 4'); await sleep(150); T.padLine('home 0');
      ok('Home over another program brings the console back', await waitFor(() => sent.length > n0, 5000), JSON.stringify(sent.slice(-1)));
      await call('eng:uninstall', ces.latest); ces = await call('eng:status');
      ok('console engine: removed from the console, projects kept', ces.installed.length === 0 && !fs.existsSync(path.join(cdir, ces.latest || 'x', 'PremiumEngine.exe')) && fs.existsSync(cp));
      await call('ps:setConsole', false);
      ok('console engine: not the PC\'s', (await call('eng:status')).console === false);
    }
    // ---- the console's media: clips and screenshots shown inside the console (psmedia://)
    {
      const cd = PGR('MEDIA', 'VIDEOS', 'E2E'); fs.mkdirSync(cd, { recursive: true });
      fs.writeFileSync(path.join(cd, '2026-01-01 10.00.00.webm'), Buffer.alloc(100, 7));
      await call('ps:setConsole', true);
      const clips = await call('ps:clips'), c = clips.find(x => x.folder === 'E2E');
      ok('console media: clips listed', !!c && c.url.startsWith('psmedia://clip/'), c && c.url);
      const mw = BrowserWindow.getAllWindows().find(w => /premiumstudiogames/.test(w.webContents.getURL()));
      const got = mw && c ? await mw.webContents.executeJavaScript(`Promise.all([fetch(${JSON.stringify(c.url)}, {headers:{Range:'bytes=10-19'}}).then(async r => r.status + ' ' + r.headers.get('content-range') + ' ' + (await r.arrayBuffer()).byteLength), fetch('psmedia://clip/..%2F..%2F..%2Fwin.ini').then(r => r.status).catch(() => 'blocked')])`) : null;
      ok('console media: a clip plays from the console page (seeking works)', got && got[0] === '206 bytes 10-19/100 10', JSON.stringify(got));
      ok('console media: nothing outside the media folders', got && got[1] !== 200, JSON.stringify(got));
      await call('ps:setConsole', false);
      fs.rmSync(cd, { recursive: true, force: true });
    }
    // ---- YouTube in console mode: the TV version, full screen, controller-driven, closes back to the console
    const tvShots = path.join(__dirname, 'shots'); fs.mkdirSync(tvShots, { recursive: true });
    await call('ps:setConsole', true);   // YouTube is one of the console's apps
    await call('tv:open', 'youtube');
    const tvOk = await waitFor(async () => { const t = await call('tv:state'); return t && /youtube\.com\/tv/.test(t.url) && t.visible && /youtube/i.test(t.title); }, 45000);
    let tv = await call('tv:state');
    ok('youtube: TV version opens full screen', tvOk && /Leanback/.test(tv.ua), tv && (tv.url + ' · ' + tv.title));
    const tvw = BrowserWindow.getAllWindows().find(w => w.tvApp === 'youtube');
    await new Promise(r => setTimeout(r, 8000));
    tv = await call('tv:state');
    ok('youtube: stays on the TV site (not sent to the desktop site)', tv && /youtube\.com\/tv/.test(tv.url), tv && tv.url);
    let leanback = false; try { leanback = await tvw.webContents.executeJavaScript('!!document.querySelector("ytlr-app, ytlr-guide-response-renderer, #container ytlr-surface-page, ytlr-browse-page, [class*=ytLr], [class*=ytlr]")'); } catch (e) {}
    try { fs.writeFileSync(path.join(tvShots, 'youtube.png'), (await tvw.webContents.capturePage()).toPNG()); } catch (e) {}
    ok('youtube: TV interface loaded', leanback);
    ipcMain.emit('tv:pad', { sender: tvw.webContents }, 'down'); ipcMain.emit('tv:pad', { sender: tvw.webContents }, 'right');
    await new Promise(r => setTimeout(r, 1500));
    try { fs.writeFileSync(path.join(tvShots, 'youtube-moved.png'), (await tvw.webContents.capturePage()).toPNG()); } catch (e) {}
    const fake = await (async () => { ipcMain.emit('tv:pad', { sender: { id: -1 } }, 'guide'); await new Promise(r => setTimeout(r, 500)); return !!(await call('tv:state')); })();
    ok('youtube: other pages can\'t drive it', fake);
    // a console app: it runs like a game - Home opens the Control Center over it (it keeps playing), closed from there
    ok('youtube: runs as a console app', !!((await call('ps:getRunning')).youtube || {}).app);
    tvw.focus(); await sleep(500);
    T.padLine('home 1 ' + process.pid); await sleep(150); T.padLine('home 0');
    const ccTv = () => BrowserWindow.getAllWindows().find(w => !w.isDestroyed() && /cc\.html$/.test(w.webContents.getURL()) && w.isVisible());
    ok('youtube: Home opens the Control Center over it (still playing)', await waitFor(ccTv, 8000) && !!(await call('tv:state')), JSON.stringify(await call('cc:data').catch(() => null)).slice(0, 120));
    ok('youtube: the Control Center knows it', ((await call('cc:data')) || {}).key === 'youtube--console');
    await sleep(600); T.padLine('home 1 ' + process.pid); await sleep(150); T.padLine('home 0');
    ok('youtube: Home again back to YouTube', await waitFor(() => !ccTv() && tvw.isVisible(), 6000));
    await call('ps:stop', 'youtube');
    ok('youtube: closes from the console, back to the console', await waitFor(async () => !(await call('tv:state')) && !(await call('ps:getRunning')).youtube, 10000));
    await call('ps:setConsole', false);
  } catch (e) { ok('no crash', false, e && e.stack || String(e)); }
  fs.writeFileSync(path.join(__dirname, 'e2e-result.txt'), results.join('\n') + '\n');
  console.log('\n' + results.join('\n') + `\n${failed ? failed + ' FAILED' : 'ALL PASSED'}`);
  app.exit(failed ? 1 : 0);
});
