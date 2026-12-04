// جزر المبدعين أونلاين: the game's own code (games/blockfall/web/desk/islands.js) against the Firestore emulator and the real rules:
// publish (in parts), everyone lists and plays it (plays counted), only the maker takes it back or publishes it again.
import { createRequire } from 'module';
import assert from 'assert';
const require = createRequire(import.meta.url);
process.env.BF_TEST_FS = 'http://' + (process.env.FIRESTORE_EMULATOR_HOST || '127.0.0.1:8080') + '/v1';
const b = o => Buffer.from(JSON.stringify(o)).toString('base64url');
const tok = u => b({ alg: 'none', typ: 'JWT' }) + '.' + b({ sub: u, user_id: u, aud: 'premium-studio-f9bc9', iss: 'https://securetoken.google.com/premium-studio-f9bc9', iat: Math.floor(Date.now() / 1000), exp: Math.floor(Date.now() / 1000) + 3600, firebase: { sign_in_provider: 'password' } }) + '.';
const mk = (u, n, kind) => require('../games/blockfall/web/desk/islands.js')({ kind, SRV: { token: async () => tok(u), uid: () => u, account: () => ({ username: n, uid: u }) } });
const J = async p => JSON.parse(await p);
const A = mk('alice', 'alice'), B = mk('bob', 'bob');
const data = JSON.stringify({ v: 1, isl: { name: 'جزيرة', gv: 'flat1', menus: { main: { pos: 'r' } } }, save: 'x'.repeat(2000000) });   // more than one part
let r = await J(A.publish(JSON.stringify({ title: 'جزيرة أليس', desc: 'وصف', mode: 's' }), data, ''));
assert.ok(r.ok, 'publish: ' + r.err); const id = r.r;
r = await J(B.list()); assert.ok(r.ok, 'list: ' + r.err); assert.equal(r.r.length, 1); assert.equal(r.r[0].title, 'جزيرة أليس'); assert.equal(r.r[0].authorName, 'alice'); assert.equal(r.r[0].mode, 's');
r = await J(B.get(id)); assert.ok(r.ok, 'get: ' + r.err); assert.equal(r.r.data.save.length, 2000000); assert.equal(r.r.data.isl.menus.main.pos, 'r');
await new Promise(res => setTimeout(res, 800));
r = await J(B.list()); assert.equal(r.r[0].plays, 1, 'plays counted');
r = await J(B.remove(id)); assert.ok(!r.ok, 'someone else cannot take it back');
r = await J(A.publish(JSON.stringify({ title: 'v2', desc: '', mode: 'c' }), data, id)); assert.ok(r.ok, 'publish again: ' + r.err);
r = await J(A.list()); assert.deepEqual(r.r.map(c => c.title), ['v2'], 'the old copy went');
r = await J(A.remove(r.r[0].id)); assert.ok(r.ok, 'remove: ' + r.err);
r = await J(A.list()); assert.equal(r.r.length, 0);
// players' mods: the same, kept apart from the islands
const AM = mk('alice', 'alice', 'blockfall-mod'), BM = mk('bob', 'bob', 'blockfall-mod');
r = await J(A.publish(JSON.stringify({ title: 'جزيرة', desc: '', mode: 'c' }), data, '')); assert.ok(r.ok);
r = await J(AM.publish(JSON.stringify({ title: 'مود السرعة', desc: 'أسرع', mode: 'c' }), JSON.stringify({ v: 1, mod: { name: 'مود السرعة', rules: { speed: 2 } } }), '')); assert.ok(r.ok, 'mod publish: ' + r.err); const mid = r.r;
r = await J(BM.list()); assert.deepEqual(r.r.map(c => c.title), ['مود السرعة']);
r = await J(B.list()); assert.deepEqual(r.r.map(c => c.title), ['جزيرة'], 'islands and mods apart');
r = await J(BM.get(mid)); assert.equal(r.r.data.mod.rules.speed, 2);
console.log('islands and mods: all good');
