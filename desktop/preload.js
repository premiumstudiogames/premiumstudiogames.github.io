'use strict';
// Bridge between the Premium Games store page and the desktop client.
const { contextBridge, ipcRenderer } = require('electron');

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
    getInstalled: () => ipcRenderer.invoke('ps:getInstalled'),
    // a friend's call: the call window over everything (and back here when it's answered or declined there)
    callRing: c => ipcRenderer.invoke('ps:callRing', c), callStop: id => ipcRenderer.invoke('ps:callStop', id), callPending: () => ipcRenderer.invoke('ps:callPending'),
    onCallAction: cb => { const f = (e, a) => cb(a || {}); ipcRenderer.on('ps:call-action', f); return () => ipcRenderer.removeListener('ps:call-action', f); },
    install: (id, opts) => ipcRenderer.invoke('ps:install', id, opts),
    getLatest: () => ipcRenderer.invoke('ps:getLatest'),
    uninstall: id => ipcRenderer.invoke('ps:uninstall', id),
    launch: (id, edition, opts) => ipcRenderer.invoke('ps:launch', id, edition, opts),
    gameVersions: gid => ipcRenderer.invoke('ps:gameVersions', gid),   // BLOCKFALL's versions, for its console menu
    // the console's own files (settings, game lists, per-game picks, activity)
    consoleFiles: { get: name => ipcRenderer.invoke('cs:get', name), set: (name, data) => ipcRenderer.invoke('cs:set', name, data), log: (type, data) => ipcRenderer.invoke('cs:log', type, data) },
    nativePad: () => ipcRenderer.invoke('ps:nativePad'),
    onGuide: cb => { const f = (e, d) => cb(d || {}); ipcRenderer.on('bp:guide', f); return () => ipcRenderer.removeListener('bp:guide', f); },
    onNativePad: cb => { const f = (e, on) => cb(!!on); ipcRenderer.on('bp:nativePad', f); return () => ipcRenderer.removeListener('bp:nativePad', f); },
    showFolder: id => ipcRenderer.invoke('ps:showFolder', id),
    setUser: u => ipcRenderer.invoke('ps:setUser', u),
    setOwned: o => ipcRenderer.invoke('ps:setOwned', o),
    fullscreen: on => ipcRenderer.invoke('ps:fullscreen', !!on),
    screenshots: gid => ipcRenderer.invoke('ps:screenshots', gid),
    verify: id => ipcRenderer.invoke('ps:verify', id),
    setAuto: (id, on) => ipcRenderer.invoke('ps:autoupdate', id, !!on),
    shareGame: id => ipcRenderer.invoke('ps:shareGame', id),
    myWorlds: () => ipcRenderer.invoke('ps:myWorlds'),
    workshopUpload: (w, t, d) => ipcRenderer.invoke('ps:workshopUpload', w, t, d),
    workshopGet: (id, n, m) => ipcRenderer.invoke('ps:workshopGet', id, n, m),
    remoteInput: (id, ev) => ipcRenderer.invoke('ps:remoteInput', id, ev),
    shortcut: id => ipcRenderer.invoke('ps:shortcut', id),
    getSettings: () => ipcRenderer.invoke('ps:getSettings'),
    setParental: o => ipcRenderer.invoke('ps:setParental', o),
    setSettings: o => ipcRenderer.invoke('ps:setSettings', o),
    power: what => ipcRenderer.invoke('ps:power', what),
    focusMain: () => ipcRenderer.invoke('ps:focusMain'),
    consoleMode: true,
    setConsole: on => ipcRenderer.invoke('ps:setConsole', !!on),   // the console screen is open (games start full screen, Home opens the Control Center over them)
    onConsoleHome: cb => { const f = (e, d) => cb(d); ipcRenderer.on('bp:home', f); return () => ipcRenderer.removeListener('bp:home', f); },
    openShots: file => ipcRenderer.invoke('ps:openShots', file),
    clips: () => ipcRenderer.invoke('ps:clips'),
    openClips: () => ipcRenderer.invoke('ps:openClips'),
    disk: () => ipcRenderer.invoke('ps:disk'),
    tv: { open: app => ipcRenderer.invoke('tv:open', app), close: () => ipcRenderer.invoke('tv:close'), apps: ['youtube'],
      onClosed: cb => { const f = (e, a) => cb(a); ipcRenderer.on('tv:closed', f); return () => ipcRenderer.removeListener('tv:closed', f); } },
    retryOnline: () => ipcRenderer.invoke('ps:retryOnline'),
    onProgress: cb => { const f = (e, p) => cb(p); ipcRenderer.on('ps:progress', f); return () => ipcRenderer.removeListener('ps:progress', f); },
    getRunning: () => ipcRenderer.invoke('ps:getRunning'),
    stop: id => ipcRenderer.invoke('ps:stop', id),
    setCover: (id, dataUrl) => ipcRenderer.invoke('ps:setCover', id, dataUrl),
    gameIcons: () => ipcRenderer.invoke('ps:gameIcons'),
    onIconsChanged: cb => { const f = () => cb(); ipcRenderer.on('ps:icons-changed', f); return () => ipcRenderer.removeListener('ps:icons-changed', f); },
    onRunning: cb => { const f = (e, r) => cb(r); ipcRenderer.on('ps:running', f); return () => ipcRenderer.removeListener('ps:running', f); },
    engine: {
      status: () => ipcRenderer.invoke('eng:status'),
      install: ver => ipcRenderer.invoke('eng:install', ver),
      uninstall: ver => ipcRenderer.invoke('eng:uninstall', ver),
      launch: (ver, project) => ipcRenderer.invoke('eng:launch', ver, project),
      newProject: (ver, templ, name) => ipcRenderer.invoke('eng:new', ver, templ, name),
      showFolder: what => ipcRenderer.invoke('eng:showFolder', what),
      onChanged: cb => { const f = () => cb(); ipcRenderer.on('eng:changed', f); return () => ipcRenderer.removeListener('eng:changed', f); }
    },
    // PMS (PREMIUM Modular System): a game's parts
    pms: { open: (id, part) => ipcRenderer.invoke('pms:open', id, part), status: id => ipcRenderer.invoke('pms:status', id) },
    onInstalledChanged: cb => { const f = () => cb(); ipcRenderer.on('ps:installed-changed', f); return () => ipcRenderer.removeListener('ps:installed-changed', f); }
  });
}

// PMS on an installed game's page: a button that opens its parts (add / remove), shown when the game has them
if (ok) {
  let t = null;
  const draw = async () => { try {
    const v = document.getElementById('gameView'), gid = decodeURIComponent((location.hash || '').slice(1)), old = document.getElementById('psPmsBtn');
    if (!v || v.hidden || !/^[a-z0-9-]{1,64}$/.test(gid)) { if (old) old.remove(); return; }
    const st = await ipcRenderer.invoke('pms:status', gid).catch(() => null);
    if (!st || !st.modules || !st.modules.length) { if (old) old.remove(); return; }
    const n = st.modules.filter(m => m.installed).length, sig = gid + ':' + n + '/' + st.modules.length;
    if (old && old.dataset.sig === sig) return; if (old) old.remove();
    const b = document.createElement('button'); b.id = 'psPmsBtn'; b.dataset.sig = sig; b.type = 'button';
    b.innerHTML = '<span style="font-size:16px">🧩</span> المحتوى (PMS) <span style="opacity:.7">' + n + '/' + st.modules.length + '</span>';
    b.title = 'PREMIUM Modular System: أضف أو احذف أجزاء اللعبة';
    b.style.cssText = 'position:fixed;left:24px;bottom:24px;z-index:9999;display:flex;align-items:center;gap:8px;padding:11px 18px;background:#121826;color:#eef2f8;border:1px solid #ffcc1f;font:600 14px "Segoe UI",Tahoma,sans-serif;cursor:pointer;box-shadow:0 6px 24px rgba(0,0,0,.45)';
    b.onclick = () => ipcRenderer.invoke('pms:open', gid);
    document.body.appendChild(b);
  } catch (e) {} };
  const soon = () => { clearTimeout(t); t = setTimeout(draw, 300); };
  window.addEventListener('hashchange', soon);
  ipcRenderer.on('ps:installed-changed', soon);
  window.addEventListener('DOMContentLoaded', () => { soon(); const v = document.getElementById('gameView'); if (v) new MutationObserver(soon).observe(v, { attributes: true, attributeFilter: ['hidden'] }); });
}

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

