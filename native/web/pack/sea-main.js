// The game's program (a Node single executable): the Premium Web Runtime next to it (runtime/) runs the game next to it (game/).
// Falcon (Premium Engine's protection): at build time CI seals this file (native/web/falcon/falcon.js): SEAL then holds the
// hash of the build's file list, the key of the game's sealed code (game/game.falcon) and the hash of the test key. Before
// anything runs, every file of the build is checked against that list; tools that change a running game (NODE_OPTIONS
// --require / --inspect, a test drive) are refused. Not sealed (a plain build): it starts as before.
const path = require('path'), Module = require('module'), fs = require('fs'), crypto = require('crypto');
const SEAL = null;
const dir = SEAL && process.env.PW_FALCON_ROOT ? path.resolve(process.env.PW_FALCON_ROOT) : path.dirname(process.execPath);
if (SEAL) {
  const sha = b => crypto.createHash('sha256').update(b).digest('hex');
  const fail = (msg, why) => {
    try { fs.appendFileSync(path.join(require('os').tmpdir(), 'falcon.log'), new Date().toISOString() + ' ' + why + '\n'); } catch (e) {}
    const text = 'Falcon 🦅\n\n' + msg;
    if (process.platform === 'win32') { try { require('child_process').spawnSync('powershell', ['-NoProfile', '-WindowStyle', 'Hidden', '-Command', "Add-Type -AssemblyName PresentationFramework; [System.Windows.MessageBox]::Show($env:FALCON_MSG, 'Falcon') | Out-Null"], { env: Object.assign({}, process.env, { FALCON_MSG: text }), windowsHide: true, timeout: 120000 }); } catch (e) {} }
    else console.error(text + '\n(' + why + ')');
    process.exit(3); };
  // tools that run code inside the game or watch it run
  const bad = /(^|\s)(-r|--require|--import|--loader|--experimental-loader|--inspect[\w-]*|--debug[\w-]*|--cpu-prof|--heap-prof|--prof|--eval|-e|--experimental-vm-modules)(\s|=|$)/;
  if (bad.test(process.env.NODE_OPTIONS || '') || process.execArgv.some(a => bad.test(a))) fail('اللعبة ما تشتغل مع أدوات التعديل أو التصحيح. سكّرها وشغّل اللعبة من Premium Games.', 'node options: ' + (process.env.NODE_OPTIONS || process.execArgv.join(' ')));
  try { if (require('inspector').url()) fail('اللعبة ما تشتغل مع أدوات التصحيح.', 'inspector'); } catch (e) {}
  // the build's files, each as it left CI
  let man; try { man = JSON.parse(fs.readFileSync(path.join(dir, 'falcon.sig'), 'utf8')); } catch (e) { fail('ملفات اللعبة ناقصة. أعد تثبيتها من Premium Games.', 'no falcon.sig'); }
  const list = JSON.stringify(man.files || []);
  if (sha(list) !== SEAL.m) fail('ملفات اللعبة متعدّلة أو تالفة. أعد تثبيتها من Premium Games.', 'file list changed');
  try { if (!crypto.verify(null, Buffer.from(list), crypto.createPublicKey({ key: Buffer.from(man.pub, 'base64'), format: 'der', type: 'spki' }), Buffer.from(man.sig, 'base64'))) throw 0; } catch (e) { fail('ملفات اللعبة متعدّلة أو تالفة. أعد تثبيتها من Premium Games.', 'signature'); }
  for (const [rel, h] of man.files) { let b; try { b = fs.readFileSync(path.join(dir, rel)); } catch (e) { fail('ملف من ملفات اللعبة ناقص. أعد تثبيتها من Premium Games.', 'missing ' + rel); } if (sha(b) !== h) fail('ملفات اللعبة متعدّلة أو تالفة. أعد تثبيتها من Premium Games.', 'changed ' + rel); }
  // the test key (CI's play test only): lets a test drive the game; never in the zip players get
  let test = false; try { test = sha(fs.readFileSync(path.join(dir, 'falcon-test.key'), 'utf8').trim()) === SEAL.t; } catch (e) {}
  if (!test) {
    for (let i = 2; i < process.argv.length; i++) if (process.argv[i] === '--drive') { process.argv.splice(i, 2); i--; }
    for (const k of Object.keys(process.env)) if (/^(BF_TEST_|PW_CPUPROF$|PW_MODULE$)/.test(k)) delete process.env[k];
  }
  process.env.PW_GAME = path.join(dir, 'game');
  const key = Buffer.alloc(32); for (let i = 0; i < 32; i++) key[i] = SEAL.k[i] ^ SEAL.x[i];
  Object.defineProperty(globalThis, Symbol.for('premium.falcon'), { value: Object.freeze({ key, test, m: SEAL.m }), enumerable: false, configurable: false, writable: false });
} else process.env.PW_GAME = process.env.PW_GAME || path.join(dir, 'game');
Module.createRequire(path.join(dir, 'runtime', 'boot.js'))('./boot.js');
