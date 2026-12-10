// Falcon 🦅 — Premium Engine's protection, applied to a finished build folder before it is zipped (CI) :
//   node falcon.js seal <build folder> <sea-main.js> <sealed sea-main out> <test key out>
// 1. Mask: the runtime's, the desk side's and the game's own scripts are minified and their local names mangled.
// 2. Vault: the game's page code (game/play: .js .html .css .json) goes into game/game.falcon, AES-256-GCM, a new key per build.
// 3. Shield: every file of the build is hashed (SHA-256); the list is signed (Ed25519: FALCON_SIGN_KEY, else a key made
//    for this build) into falcon.sig.
// 4. Seal: the program's start script gets the list's hash, the vault key (in two halves) and the test key's hash; it
//    checks all of it before the game starts (native/web/pack/sea-main.js).
'use strict';
const fs = require('fs'), path = require('path'), crypto = require('crypto'), zlib = require('zlib');
const [cmd, ROOT, SEA_IN, SEA_OUT, TESTKEY_OUT] = process.argv.slice(2);
if (cmd !== 'seal' || !ROOT || !SEA_IN || !SEA_OUT || !TESTKEY_OUT) { console.error('usage: node falcon.js seal <build> <sea-main.js> <out.js> <testkey out>'); process.exit(2); }
const terser = require('terser');
const sha = b => crypto.createHash('sha256').update(b).digest('hex');
const walk = (d, base = d) => fs.readdirSync(d, { withFileTypes: true }).flatMap(e => { const p = path.join(d, e.name); return e.isDirectory() ? walk(p, base) : [path.relative(base, p).split(path.sep).join('/')]; });
const opts = { parse: { bare_returns: true }, compress: false, mangle: { keep_fnames: true, keep_classnames: true }, keep_fnames: true, keep_classnames: true, format: { comments: false, ascii_only: false } };
(async () => {
  const t0 = Date.now();
  // ---- 1. mask
  const mask = [...fs.readdirSync(path.join(ROOT, 'runtime')).filter(f => f.endsWith('.js')).map(f => 'runtime/' + f),
    ...walk(path.join(ROOT, 'game')).filter(f => /^(desk|play)\/.*\.js$/.test(f) && !/jsmpeg|three|\.min\./.test(f)).map(f => 'game/' + f)];
  let before = 0, after = 0;
  for (const rel of mask) { const p = path.join(ROOT, rel), src = fs.readFileSync(p, 'utf8');
    const r = await terser.minify({ [rel]: src }, opts); if (!r.code) throw new Error('mask ' + rel);
    fs.writeFileSync(p, r.code); before += src.length; after += r.code.length; }
  console.log(`falcon: masked ${mask.length} scripts (${(before / 1e6).toFixed(2)} → ${(after / 1e6).toFixed(2)} MB)`);
  // ---- 2. vault
  const key = crypto.randomBytes(32), iv = crypto.randomBytes(12);
  const inVault = walk(path.join(ROOT, 'game')).filter(f => /^play\/.*\.(js|html|css|json)$/i.test(f));
  const pack = {}; for (const rel of inVault) pack[rel] = fs.readFileSync(path.join(ROOT, 'game', rel)).toString('base64');
  const c = crypto.createCipheriv('aes-256-gcm', key, iv); const ct = Buffer.concat([c.update(zlib.gzipSync(Buffer.from(JSON.stringify(pack)), { level: 9 })), c.final()]);
  fs.writeFileSync(path.join(ROOT, 'game', 'game.falcon'), Buffer.concat([Buffer.from('PWFV1'), iv, c.getAuthTag(), ct]));
  for (const rel of inVault) fs.rmSync(path.join(ROOT, 'game', rel));
  console.log(`falcon: vault holds ${inVault.length} files (${(ct.length / 1e6).toFixed(2)} MB)`);
  // ---- 3. shield
  const files = walk(ROOT).filter(f => !/^[^/]+\.exe$/i.test(f) && f !== 'falcon.sig' && f !== 'falcon-test.key').sort().map(f => [f, sha(fs.readFileSync(path.join(ROOT, f)))]);
  const list = JSON.stringify(files);
  const priv = process.env.FALCON_SIGN_KEY ? crypto.createPrivateKey(process.env.FALCON_SIGN_KEY) : crypto.generateKeyPairSync('ed25519').privateKey;
  const pub = crypto.createPublicKey(priv).export({ format: 'der', type: 'spki' }).toString('base64');
  fs.writeFileSync(path.join(ROOT, 'falcon.sig'), JSON.stringify({ v: 1, files, pub, sig: crypto.sign(null, Buffer.from(list), priv).toString('base64') }));
  console.log(`falcon: shield covers ${files.length} files`);
  // ---- 4. seal
  const testKey = crypto.randomBytes(32).toString('hex'); fs.writeFileSync(TESTKEY_OUT, testKey);
  const half = crypto.randomBytes(32), other = Buffer.from(key.map((b, i) => b ^ half[i]));
  const seal = { m: sha(list), k: [...half], x: [...other], t: sha(testKey) };
  const src = fs.readFileSync(SEA_IN, 'utf8'); if (!src.includes('const SEAL = null;')) throw new Error('sea-main has no SEAL line');
  const r = await terser.minify(src.replace('const SEAL = null;', 'const SEAL = ' + JSON.stringify(seal) + ';'), { compress: false, mangle: { toplevel: true }, format: { comments: false } });
  fs.writeFileSync(SEA_OUT, r.code);
  console.log(`falcon: sealed in ${((Date.now() - t0) / 1000).toFixed(1)} s`);
})().catch(e => { console.error('falcon: ' + (e && e.stack || e)); process.exit(1); });
