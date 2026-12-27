// One-time move of سُفرة data into Firebase, then deploy rules + hosting. Runs in Google Cloud Shell.
import { readFileSync, readdirSync, statSync } from 'fs';
import { execSync } from 'child_process';
import { createHash } from 'crypto';
import { gzipSync } from 'zlib';
const P = 'sofra-b860d', API_KEY = 'AIzaSyAS9YLMKwjwf7QTXVWJlGHxDeJr9tUuhYY', DOMAIN = '@sofra.app';
const DEFAULT_CODE_HASH = '31be397aba23e2c1ff376db0f79dab30fd17abfb2c20126506ade43f494212ed';
const token = execSync('gcloud auth print-access-token').toString().trim();
const H = { Authorization: 'Bearer ' + token, 'x-goog-user-project': P, 'Content-Type': 'application/json' };
async function call(method, url, body, headers = H) {
  const r = await fetch(url, { method, headers, body: body == null ? undefined : (typeof body === 'string' || body instanceof Buffer ? body : JSON.stringify(body)) });
  const t = await r.text(); let j; try { j = JSON.parse(t); } catch { j = t; }
  if (!r.ok) throw new Error(method + ' ' + url + ' -> ' + r.status + ' ' + t.slice(0, 400));
  return j;
}
const step = process.argv[2] || 'all';
const sha = s => createHash('sha256').update(s).digest('hex');

// ---------- Firestore REST value encoding ----------
const enc = v => {
  if (v === null || v === undefined) return { nullValue: null };
  if (typeof v === 'boolean') return { booleanValue: v };
  if (typeof v === 'number') return Number.isInteger(v) ? { integerValue: String(v) } : { doubleValue: v };
  if (typeof v === 'string') return { stringValue: v };
  if (Array.isArray(v)) return { arrayValue: { values: v.map(enc) } };
  return { mapValue: { fields: Object.fromEntries(Object.entries(v).map(([k, x]) => [k, enc(x)])) } };
};
async function writeDocs(docs) { // [{path, data}]
  for (let i = 0; i < docs.length; i += 400) {
    const writes = docs.slice(i, i + 400).map(d => ({ update: { name: `projects/${P}/databases/(default)/documents/${d.path}`, fields: enc(d.data).mapValue.fields } }));
    await call('POST', `https://firestore.googleapis.com/v1/projects/${P}/databases/(default)/documents:commit`, { writes });
  }
}

async function migrate() {
  const data = JSON.parse(readFileSync('data.json', 'utf8'));
  const docs = [], users = [];
  const settings = { ...(data.settings?.main || {}) }; const codeHash = settings.adminCodeHash || DEFAULT_CODE_HASH; delete settings.adminCodeHash;
  docs.push({ path: 'settings/main', data: settings });
  docs.push({ path: 'codes/' + codeHash, data: { t: Date.now() } });
  let hasOwner = false;
  for (const [id, a0] of Object.entries(data.accounts || {})) {
    const key = /^[cs]/.test(id) ? id : 'c' + id; const a = { ...a0 }; const pwHash = a.hash; delete a.hash;
    const phone = a.phone || key.slice(1); a.phone = phone;
    docs.push({ path: 'accounts/' + key, data: a });
    if (a.idHash) docs.push({ path: `ids/${key[0]}_${a.idHash}`, data: { key } });
    if (key[0] === 'c') docs.push({ path: 'refs/SF' + phone.slice(-6), data: { key } });
    if (a.role === 'owner') hasOwner = true;
    if (pwHash) docs.push({ path: 'legacy/' + key, data: { hash: pwHash } });
    if (pwHash) users.push({ localId: key, email: key + DOMAIN, passwordHash: Buffer.from(pwHash, 'hex').toString('base64url'), salt: Buffer.from('sofra:' + phone + ':').toString('base64url') });
  }
  if (hasOwner) docs.push({ path: 'meta/owner', data: { t: Date.now() } });
  for (const [col, ds] of Object.entries(data)) {
    if (['settings', 'accounts'].includes(col)) continue;
    for (const [id, d] of Object.entries(ds)) docs.push({ path: col + '/' + id, data: d });
  }
  await writeDocs(docs); console.log('documents written:', docs.length);
  const r = await call('POST', `https://identitytoolkit.googleapis.com/v1/projects/${P}/accounts:batchCreate`, { hashAlgorithm: 'SHA256', rounds: 1, passwordHashOrder: 'SALT_AND_PASSWORD', users });
  console.log('sign-in accounts moved:', users.length, 'errors:', JSON.stringify(r.error || []));
}

async function testHash() { // proves old passwords keep working
  const phone = '0599999999', pw = '4321', key = 'ztest' + Date.now();
  const h = sha('sofra:' + phone + ':' + pw);
  await call('POST', `https://identitytoolkit.googleapis.com/v1/projects/${P}/accounts:batchCreate`, { hashAlgorithm: 'SHA256', rounds: 1, passwordHashOrder: 'SALT_AND_PASSWORD', users: [{ localId: key, email: key + DOMAIN, passwordHash: Buffer.from(h, 'hex').toString('base64url'), salt: Buffer.from('sofra:' + phone + ':').toString('base64url') }] });
  let ok = false;
  try { await call('POST', `https://identitytoolkit.googleapis.com/v1/accounts:signInWithPassword?key=${API_KEY}`, { email: key + DOMAIN, password: pw, returnSecureToken: true }, { 'Content-Type': 'application/json' }); ok = true; } catch (e) { console.log(String(e).slice(0, 300)); }
  await call('POST', `https://identitytoolkit.googleapis.com/v1/projects/${P}/accounts:delete`, { localId: key });
  console.log('OLD PASSWORD CHECK:', ok ? 'PASS' : 'FAIL'); if (!ok) process.exit(1);
}

async function rules() {
  const content = readFileSync('firestore.rules', 'utf8');
  const rs = await call('POST', `https://firebaserules.googleapis.com/v1/projects/${P}/rulesets`, { source: { files: [{ name: 'firestore.rules', content }] } });
  const rel = `projects/${P}/releases/cloud.firestore`;
  try { await call('PATCH', `https://firebaserules.googleapis.com/v1/${rel}`, { release: { name: rel, rulesetName: rs.name } }); }
  catch { await call('POST', `https://firebaserules.googleapis.com/v1/projects/${P}/releases`, { name: rel, rulesetName: rs.name }); }
  console.log('rules deployed:', rs.name);
}

async function ensureSite(id) {
  try { await call('POST', `https://firebasehosting.googleapis.com/v1beta1/projects/${P}/sites?siteId=${id}`, {}); console.log('site created', id); return true; }
  catch (e) { if (String(e).includes('409')) { try { await call('GET', `https://firebasehosting.googleapis.com/v1beta1/projects/${P}/sites/${id}`); return true; } catch { return false; } } return false; }
}
async function hosting(site) {
  const cfg = JSON.parse(readFileSync('firebase.json', 'utf8')).hosting;
  const v = await call('POST', `https://firebasehosting.googleapis.com/v1beta1/sites/${site}/versions`, { config: { headers: cfg.headers.map(h => ({ glob: h.source, headers: Object.fromEntries(h.headers.map(x => [x.key, x.value])) })) } });
  const files = {}, blobs = {};
  for (const f of readdirSync('public')) { if (!statSync('public/' + f).isFile()) continue; const gz = gzipSync(readFileSync('public/' + f)); const h = sha(gz); files['/' + f] = h; blobs[h] = gz; }
  const pop = await call('POST', `https://firebasehosting.googleapis.com/v1beta1/${v.name}:populateFiles`, { files });
  for (const h of pop.uploadRequiredHashes || []) await call('POST', `${pop.uploadUrl}/${h}`, blobs[h], { Authorization: H.Authorization, 'x-goog-user-project': P, 'Content-Type': 'application/octet-stream' });
  await call('PATCH', `https://firebasehosting.googleapis.com/v1beta1/${v.name}?update_mask=status`, { status: 'FINALIZED' });
  await call('POST', `https://firebasehosting.googleapis.com/v1beta1/sites/${site}/releases?versionName=${v.name}`, {});
  console.log('LIVE: https://' + site + '.web.app');
}

if (step === 'test') await testHash();
if (step === 'all' || step === 'migrate') { await migrate(); }
if (step === 'all' || step === 'rules') await rules();
if (step === 'all' || step === 'hosting') {
  await hosting(P);
  for (const id of ['sofra-app', 'sofra-sa', 'sofraapp', 'sofra-restaurant']) { if (await ensureSite(id)) { await hosting(id); break; } }
}
