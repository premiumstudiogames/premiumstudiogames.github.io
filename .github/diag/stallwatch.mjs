// Runs the game under the inspector and, when its drive log stops moving for a while, pauses it and prints where the
// JavaScript is (a few samples), so a game that freezes on a test machine says where.
//   node stallwatch.mjs <runtime dir> <game dir> <drive file> <log file> [stall seconds]
import { spawn } from 'node:child_process'; import fs from 'node:fs'; import path from 'node:path';
const [rt, game, drive, log, stallS = '150'] = process.argv.slice(2); const dlog = drive + '.log';
const child = spawn(process.execPath, ['--inspect=127.0.0.1:9229', path.join(rt, 'boot.js'), game, '--size', '800x450', '--drive', drive, '--log', log], { stdio: 'inherit' });
let last = 0, lastT = Date.now(), done = false; child.on('exit', c => { done = true; console.log('[watch] game exited', c); process.exit(0); });
const sample = async () => { const r = await (await fetch('http://127.0.0.1:9229/json')).json(); const ws = new WebSocket(r[0].webSocketDebuggerUrl); const scripts = {}; let id = 0, n = 0;
  const send = (m, p) => ws.send(JSON.stringify({ id: ++id, method: m, params: p || {} }));
  await new Promise(res => { ws.onopen = () => { send('Debugger.enable'); setTimeout(() => send('Debugger.pause'), 1000); };
    ws.onmessage = e => { const d = JSON.parse(e.data); if (d.result && d.result.result && d.result.result.value) console.log('[watch] state', String(d.result.result.value).slice(0, 6000)); if (d.method === 'Debugger.scriptParsed') scripts[d.params.scriptId] = d.params.url;
      if (d.method === 'Debugger.paused') { console.log('[watch] --- stack sample', n); for (const f of d.params.callFrames.slice(0, 18)) console.log('[watch]  ', f.functionName || '(anon)', (scripts[f.location.scriptId] || '').slice(-50), (f.location.lineNumber + 1) + ':' + f.location.columnNumber);
        const top=d.params.callFrames.find(f=>f.functionName==='paintPage')||d.params.callFrames[0]; const ev=(x)=>send('Debugger.evaluateOnCallFrame',{callFrameId:top.callFrameId,expression:x,returnByValue:true});
        ev("JSON.stringify({cmds:typeof cmds!=='undefined'?cmds.length:-1,strs:typeof strs!=='undefined'?strs.length:-1,native:globalThis.__pwPaintNative|0,t:performance.now()|0,els:document.querySelectorAll('*').length,shown:[...document.querySelectorAll('[id]')].filter(e=>!e.hidden&&e.offsetParent!==null&&e.getBoundingClientRect().width>0).map(e=>e.id).slice(0,60),big:[...document.querySelectorAll('*')].filter(e=>{const c=getComputedStyle(e);return e.offsetParent!==null&&((c.boxShadow&&c.boxShadow!=='none'&&/\d\d+px/.test(c.boxShadow))||(c.filter&&c.filter!=='none')||(c.backdropFilter&&c.backdropFilter!=='none'))}).map(e=>(e.id||e.className||e.tagName)+' | '+getComputedStyle(e).boxShadow+' | '+getComputedStyle(e).filter+' | '+getComputedStyle(e).backdropFilter).slice(0,30)})");
        n++; setTimeout(()=>send('Debugger.resume'),1500); if (n >= 3) { setTimeout(()=>{ ws.close(); res(); },3000); } else setTimeout(() => send('Debugger.pause'), 4000); } }; setTimeout(res, 40000); }); };
const tick = async () => { if (done) return; let sz = 0; try { sz = fs.statSync(dlog).size; } catch (e) {}
  if (sz !== last) { last = sz; lastT = Date.now(); }
  else if (Date.now() - lastT > +stallS * 1000) { console.log(`[watch] no progress for ${stallS}s: sampling`); try { await sample(); } catch (e) { console.log('[watch] sample failed', e.message); } child.kill(); return; }
  setTimeout(tick, 2000); };
setTimeout(tick, 5000);
