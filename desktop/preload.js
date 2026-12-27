'use strict';
// Bridge between the Premium Games store page and the desktop client.
const { contextBridge, ipcRenderer } = require('electron');
// errors reach the page as the player's message only (no "Error invoking remote method ..." around it)
const UNKNOWN_MSG = 'حدثت مشكلة غير معروفة، يرجى المحاولة مرة أخرى.';
const inv = (...a) => ipcRenderer.invoke(...a).catch(e => { const m = String((e && e.message) || '').replace(/^Error invoking remote method '[^']*': (Error: )?/, ''); throw new Error(/[\u0600-\u06FF]/.test(m) ? m : UNKNOWN_MSG); });

const ok = (() => {
  try { const u = new URL(location.href); return u.origin === 'https://premiumstudiogames.github.io' || (u.protocol === 'file:' && u.pathname.endsWith('offline.html')); }
  catch (e) { return false; }
})();

if (ok) {
  contextBridge.exposeInMainWorld('premiumStudio', {
    isApp: true,
    multiEdition: true,
    updatesItself: true,
    version: ipcRenderer.sendSync('app:version'),
    getInstalled: () => inv('ps:getInstalled'),
    // a friend's call: the call window over everything (and back here when it's answered or declined there)
    // accounts remembered on this PC (up to 10, like Steam)
    getOwned: () => inv('ps:getOwned'),
    screenSources: () => inv('ps:screenSources'), shareSource: id => inv('ps:shareSource', id),
    accounts: { list: () => inv('acc:list'), save: r => inv('acc:save', r), auth: uid => inv('acc:auth', uid), remove: uid => inv('acc:remove', uid) },
    blackIn: key => inv('ps:blackIn', String(key || '')), blackOut: key => inv('ps:blackOut', String(key || '')),
    titleBar: (c, s) => inv('ps:titleBar', { c, s }),
    callRing: c => inv('ps:callRing', c), callStop: id => inv('ps:callStop', id), callPending: () => inv('ps:callPending'),
    onCallAction: cb => { const f = (e, a) => cb(a || {}); ipcRenderer.on('ps:call-action', f); return () => ipcRenderer.removeListener('ps:call-action', f); },
    install: (id, opts) => inv('ps:install', id, opts),
    getLatest: () => inv('ps:getLatest'),
    uninstall: id => inv('ps:uninstall', id),
    launch: (id, edition, opts) => inv('ps:launch', id, edition, opts),
    gameVersions: gid => inv('ps:gameVersions', gid),   // BLOCKFALL's versions, for its console menu
    // the console's own files (settings, game lists, per-game picks, activity)
    consoleFiles: { get: name => inv('cs:get', name), set: (name, data) => inv('cs:set', name, data), log: (type, data) => inv('cs:log', type, data) },
    nativePad: () => inv('ps:nativePad'),
    onGuide: cb => { const f = (e, d) => cb(d || {}); ipcRenderer.on('bp:guide', f); return () => ipcRenderer.removeListener('bp:guide', f); },
    onNativePad: cb => { const f = (e, on) => cb(!!on); ipcRenderer.on('bp:nativePad', f); return () => ipcRenderer.removeListener('bp:nativePad', f); },
    showFolder: id => inv('ps:showFolder', id),
    setUser: u => inv('ps:setUser', u),
    setOwned: o => inv('ps:setOwned', o),
    fullscreen: on => inv('ps:fullscreen', !!on),
    screenshots: gid => inv('ps:screenshots', gid),
    verify: id => inv('ps:verify', id),
    setAuto: (id, on) => inv('ps:autoupdate', id, !!on),
    shareGame: id => inv('ps:shareGame', id),
    myWorlds: () => inv('ps:myWorlds'),
    workshopUpload: (w, t, d) => inv('ps:workshopUpload', w, t, d),
    workshopGet: (id, n, m) => inv('ps:workshopGet', id, n, m),
    remoteInput: (id, ev) => inv('ps:remoteInput', id, ev),
    shortcut: id => inv('ps:shortcut', id),
    getSettings: () => inv('ps:getSettings'),
    setParental: o => inv('ps:setParental', o),
    setSettings: o => inv('ps:setSettings', o),
    power: what => inv('ps:power', what),
    focusMain: () => inv('ps:focusMain'),
    consoleMode: true,
    setConsole: on => inv('ps:setConsole', !!on),   // the console screen is open (games start full screen, Home opens the Control Center over them)
    onConsoleHome: cb => { const f = (e, d) => cb(d); ipcRenderer.on('bp:home', f); return () => ipcRenderer.removeListener('bp:home', f); },
    openShots: file => inv('ps:openShots', file),
    clips: () => inv('ps:clips'),
    openClips: () => inv('ps:openClips'),
    disk: () => inv('ps:disk'),
    tv: { open: app => inv('tv:open', app), close: () => inv('tv:close'), apps: ['youtube'],
      onClosed: cb => { const f = (e, a) => cb(a); ipcRenderer.on('tv:closed', f); return () => ipcRenderer.removeListener('tv:closed', f); } },
    retryOnline: () => inv('ps:retryOnline'),
    onProgress: cb => { const f = (e, p) => cb(p); ipcRenderer.on('ps:progress', f); return () => ipcRenderer.removeListener('ps:progress', f); },
    getRunning: () => inv('ps:getRunning'),
    stop: id => inv('ps:stop', id),
    setCover: (id, dataUrl) => inv('ps:setCover', id, dataUrl),
    gameIcons: () => inv('ps:gameIcons'),
    onIconsChanged: cb => { const f = () => cb(); ipcRenderer.on('ps:icons-changed', f); return () => ipcRenderer.removeListener('ps:icons-changed', f); },
    onRunning: cb => { const f = (e, r) => cb(r); ipcRenderer.on('ps:running', f); return () => ipcRenderer.removeListener('ps:running', f); },
    engine: {
      status: () => inv('eng:status'),
      install: ver => inv('eng:install', ver),
      uninstall: ver => inv('eng:uninstall', ver),
      launch: (ver, project) => inv('eng:launch', ver, project),
      newProject: (ver, templ, name) => inv('eng:new', ver, templ, name),
      showFolder: what => inv('eng:showFolder', what),
      onChanged: cb => { const f = () => cb(); ipcRenderer.on('eng:changed', f); return () => ipcRenderer.removeListener('eng:changed', f); }
    },
    // the signed-in account's licenses (رخص), so the app knows if Premium Engine may open (رخصة مبرمج)
    setLicenses: ids => inv('lic:set', ids),
    // PMS (PREMIUM Modular System): a game's parts
    pms: { open: (id, part) => inv('pms:open', id, part), status: id => inv('pms:status', id) },
    onInstalledChanged: cb => { const f = () => cb(); ipcRenderer.on('ps:installed-changed', f); return () => ipcRenderer.removeListener('ps:installed-changed', f); }
  });
}

// PMS (a game's parts: add / remove) is managed from inside the game only, not from the store's page

// game mode: while a game is in front the page rests — animations and videos stop (Premium Games may also close it outright)
if (ok) {
  ipcRenderer.on('ps:gamemode', (e, on) => { try {
    let st = document.getElementById('psGameMode');
    if (!st) { st = document.createElement('style'); st.id = 'psGameMode'; st.textContent = 'html.ps-gm *,html.ps-gm *::before,html.ps-gm *::after{animation-play-state:paused!important;transition:none!important}'; (document.head || document.documentElement).appendChild(st); }
    document.documentElement.classList.toggle('ps-gm', !!on);
    if (on) document.querySelectorAll('video').forEach(v => { if (!v.paused) { v.dataset.gmPaused = '1'; v.pause(); } });
    else document.querySelectorAll('video[data-gm-paused]').forEach(v => { delete v.dataset.gmPaused; v.play().catch(() => {}); });
  } catch (er) {} });
}

