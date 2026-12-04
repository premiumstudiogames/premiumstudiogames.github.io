// tests: a file of commands, one a line, played against the running page.
//   wait N | js CODE | until EXPR [frames] | key CODE [down|up] | text STR | click X Y | rclick X Y | move X Y | look DX DY | wheel DY | shot NAME | quit
// results and logs go to <file>.log; shots are PNG next to the file
module.exports = (file, { G, N, ctx, log, vm }) => {
  const fs = require('fs'), path = require('path'); const dir = path.dirname(file);
  const lines = fs.readFileSync(file, 'utf8').split('\n').map(l => l.trim()).filter(l => l && !l.startsWith('#'));
  const out = path.join(dir, path.basename(file) + '.log'); fs.writeFileSync(out, '');
  const say = s => { fs.appendFileSync(out, s + '\n'); log('[drive] ' + s); };
  const ev = e => G.__pwHandle(e);
  let i = 0, wait = 0, until = null, untilMax = 0; const clickTries = new Map();
  const evalIn = code => { try { const r = vm.runInContext(code, ctx); return r; } catch (e) { return '!' + (e && e.stack || e); } };
  const keyOf = code => ({ Space: ' ', Enter: 'Enter', Escape: 'Escape', Tab: 'Tab', ShiftLeft: 'Shift', ControlLeft: 'Control' }[code] || (code.startsWith('Key') ? code.slice(3).toLowerCase() : code.startsWith('Digit') ? code.slice(5) : code));
  return {
    before(f) {
      if (wait > 0) { wait--; return; }
      if (until) { let r; try { r = evalIn(until); } catch (e) { r = false; } if (r && !(typeof r === 'string' && r[0] === '!')) { say('until ok: ' + until + ' (frame ' + f + ')'); until = null; } else if (--untilMax <= 0) { say('until TIMEOUT: ' + until + ' -> ' + r); until = null; } else return; }
      while (i < lines.length) { const l = lines[i++]; const sp = l.indexOf(' '); const cmd = sp < 0 ? l : l.slice(0, sp), rest = sp < 0 ? '' : l.slice(sp + 1); const a = rest.split(/\s+/);
        switch (cmd) {
          case 'wait': wait = +a[0] || 1; return;
          case 'js': { const r = evalIn(rest); let s; try { s = typeof r === 'string' ? r : JSON.stringify(r); } catch (e) { s = String(r); } say('js ' + rest.slice(0, 80) + ' => ' + (s === undefined ? 'undefined' : String(s).slice(0, 4000))); break; }
          case 'until': { const m = /^(.*?)(?:\s+~(\d+))?$/.exec(rest); until = m[1]; untilMax = +(m[2] || 600); return; }
          case 'key': { const k = a[0]; const kind = a[1] || 'tap'; if (kind !== 'up') ev({ t: 'keydown', code: k, key: keyOf(k), repeat: false }); if (kind === 'tap') { wait = 2; lines.splice(i, 0, 'key ' + k + ' up'); return; } if (kind === 'up') ev({ t: 'keyup', code: k, key: keyOf(k) }); break; }
          case 'text': ev({ t: 'text', s: rest }); break;
          case 'move': ev({ t: 'mousemove', x: +a[0], y: +a[1], dx: 0, dy: 0 }); break;
          case 'click': case 'rclick': { const b = cmd === 'click' ? 0 : 2; ev({ t: 'mousemove', x: +a[0], y: +a[1], dx: 0, dy: 0 }); ev({ t: 'mousedown', b, x: +a[0], y: +a[1], clicks: 1 }); ev({ t: 'mouseup', b, x: +a[0], y: +a[1], clicks: 1 }); break; }
          case 'clickel': { const r = evalIn('(()=>{const e=document.querySelector(' + JSON.stringify(rest) + ');if(!e)return null;const r=e.getBoundingClientRect();const x=r.x+r.width/2,y=r.y+r.height/2;return x>=0&&y>=0&&x<innerWidth&&y<innerHeight&&document.elementFromPoint(x,y)&&(e===document.elementFromPoint(x,y)||e.contains(document.elementFromPoint(x,y)))?[x,y]:"off"})()');
            // the element on screen and the one under its middle (menus move in 3D, screens fade in): tries again each frame for up to 10 s
            if (r === 'off' || r === null) { const n = (clickTries.get(i) || 0) + 1; if (n < 600) { clickTries.set(i, n); i--; return; } }
            if (!r || typeof r === 'string') { say('clickel: none ' + rest + ' (' + r + ')'); break; } const [x, y] = r; ev({ t: 'mousemove', x, y, dx: 0, dy: 0 }); ev({ t: 'mousedown', b: 0, x, y, clicks: 1 }); ev({ t: 'mouseup', b: 0, x, y, clicks: 1 }); say('clickel ' + rest + ' @' + (x | 0) + ',' + (y | 0)); break; }
          case 'mdown': ev({ t: 'mousedown', b: +(a[2] || 0), x: +a[0], y: +a[1], clicks: 1 }); break; case 'mup': ev({ t: 'mouseup', b: +(a[2] || 0), x: +a[0], y: +a[1], clicks: 1 }); break;
          case 'look': ev({ t: 'mousemove', x: 0, y: 0, dx: +a[0], dy: +a[1] }); break;
          case 'wheel': ev({ t: 'wheel', dx: 0, dy: +a[0], x: +(a[1] || 400), y: +(a[2] || 300) }); break;
          case 'mem': { const m = process.memoryUsage(); say('mem rss ' + (m.rss >> 20) + ' heap ' + (m.heapUsed >> 20) + ' ext ' + (m.external >> 20) + ' ab ' + (m.arrayBuffers >> 20) + (N.stats ? ' ' + N.stats() : '')); break; }
          case 'shot': N.screenshot(path.join(dir, a[0] + '.png')); say('shot ' + a[0]); return;
          case 'quit': say('quit'); setTimeout(() => { G.__host.quitPage(); }, 30); i = lines.length; return;
          default: say('? ' + l); } } },
    after() {} }; };
