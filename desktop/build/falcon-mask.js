// Falcon 🦅: the app's own scripts are minified and their local names mangled before packing (CI, before electron-builder)
const fs = require('fs'), path = require('path'), terser = require('terser');
const dir = path.join(__dirname, '..');
(async () => { for (const f of fs.readdirSync(dir).filter(f => f.endsWith('.js'))) { const p = path.join(dir, f), src = fs.readFileSync(p, 'utf8');
    const r = await terser.minify(src, { parse: { bare_returns: true }, compress: false, mangle: { keep_fnames: true, keep_classnames: true }, keep_fnames: true, keep_classnames: true, format: { comments: false } });
    fs.writeFileSync(p, r.code); console.log('falcon: masked ' + f + ' ' + src.length + ' → ' + r.code.length); } })().catch(e => { console.error(e); process.exit(1); });
