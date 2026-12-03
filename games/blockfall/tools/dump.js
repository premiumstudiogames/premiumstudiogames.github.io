(() => { const out = []; const vis = el => { const r = el.getBoundingClientRect(); if (r.width < 1 || r.height < 1) return null; const cs = getComputedStyle(el); if (cs.visibility === 'hidden' || cs.display === 'none' || +cs.opacity === 0) return null; if (r.right < 0 || r.bottom < 0 || r.left > innerWidth || r.top > innerHeight) return null; return [r, cs]; };
  const walk = (el, d) => { for (const c of el.children) { const v = vis(c); if (!v) { continue; } const [r, cs] = v; const own = [...c.childNodes].filter(n => n.nodeType === 3).map(n => n.textContent.trim()).join(' ').trim();
      const o = { t: c.tagName.toLowerCase() + (c.id ? '#' + c.id : '') + (c.className && typeof c.className === 'string' ? '.' + c.className.trim().split(/\s+/).join('.') : ''), d, r: [Math.round(r.left), Math.round(r.top), Math.round(r.width), Math.round(r.height)] };
      if (own) o.txt = own.slice(0, 40);
      if (cs.backgroundColor !== 'rgba(0, 0, 0, 0)') o.bg = cs.backgroundColor; if (cs.backgroundImage !== 'none') o.bgi = cs.backgroundImage.slice(0, 80);
      if (own || c.tagName === 'BUTTON' || c.tagName === 'INPUT') { o.f = cs.fontWeight + ' ' + cs.fontSize + ' ' + cs.fontFamily.split(',')[0]; o.c = cs.color; if (cs.textShadow !== 'none') o.ts = cs.textShadow; o.ta = cs.textAlign; }
      if (cs.borderTopWidth !== '0px') o.b = cs.borderTopWidth + ' ' + cs.borderTopColor; if (cs.borderRadius !== '0px') o.rad = cs.borderRadius; if (cs.boxShadow !== 'none') o.sh = cs.boxShadow; if (cs.opacity !== '1') o.op = cs.opacity;
      out.push(o); if (c.tagName !== 'svg' && c.tagName !== 'CANVAS') walk(c, d + 1); } };
  walk(document.body, 0); return JSON.stringify(out); })()
