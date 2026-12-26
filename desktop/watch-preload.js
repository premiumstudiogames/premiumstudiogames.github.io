'use strict';
// The watcher page (premiumstudiogames.github.io/watch.html) tells the app about calls and new messages while the store sleeps.
const { contextBridge, ipcRenderer } = require('electron');
let ok = false; try { const u = new URL(location.href); ok = u.origin === 'https://premiumstudiogames.github.io' && u.pathname.endsWith('/watch.html'); } catch (e) {}
if (ok) contextBridge.exposeInMainWorld('psWatch', { send: (type, data) => { try { ipcRenderer.send('ps:watch', String(type).slice(0, 12), JSON.parse(JSON.stringify(data == null ? null : data))); } catch (e) {} } });
