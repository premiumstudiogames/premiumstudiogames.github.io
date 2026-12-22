'use strict';
// PMS (PREMIUM Modular System) window: what the game's parts are, and choosing / applying them. Nothing else.
const { contextBridge, ipcRenderer } = require('electron');
contextBridge.exposeInMainWorld('PMSW', {
  data: () => ipcRenderer.invoke('pms:data'),
  act: (what, ids) => ipcRenderer.invoke('pms:act', what, ids),
  onProg: cb => ipcRenderer.on('pms:prog', (e, p) => cb(p))
});
