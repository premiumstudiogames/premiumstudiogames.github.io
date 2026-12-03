// a page's Worker: its code runs as this thread's global script, like in a browser (self is the global)
'use strict';
const { parentPort, workerData } = require('worker_threads');
globalThis.self = globalThis;
globalThis.postMessage = (d, tr) => parentPort.postMessage(d, Array.isArray(tr) ? tr : tr && tr.transfer ? tr.transfer : []);
globalThis.close = () => process.exit(0);
globalThis.importScripts = () => {};
const listeners = [];
globalThis.addEventListener = (t, f) => { if (t === 'message') listeners.push(f); };
globalThis.removeEventListener = (t, f) => { const i = listeners.indexOf(f); if (i >= 0) listeners.splice(i, 1); };
parentPort.on('message', d => { const e = { data: d, type: 'message' }; try { if (typeof globalThis.onmessage === 'function') globalThis.onmessage(e); for (const f of listeners) f(e); } catch (err) { parentPort.postMessage({ __pwError: String(err && err.stack || err) }); } });
(0, eval)(workerData.src);
