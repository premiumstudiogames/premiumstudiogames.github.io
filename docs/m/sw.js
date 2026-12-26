/* Premium Games mobile: opens without internet (the last copy), always fresh with it (pages and code are asked again every time, past the browser's own cache). Pages and code: the network first;
   pictures and fonts: what's kept first. Firebase and other sites are never touched here. */
const C = 'pgm-22';
const SHELL = ['./', 'index.html', 'm.css?v=21', 'm.js?v=22', 'manifest.webmanifest', 'icons/icon-192.png', '../img/brand/gems-icon.png', '../img/brand/gems-text.png'];
self.addEventListener('install', e => { e.waitUntil(caches.open(C).then(c => c.addAll(SHELL)).catch(() => {})); self.skipWaiting(); });
self.addEventListener('activate', e => { e.waitUntil(caches.keys().then(ks => Promise.all(ks.filter(k => k !== C).map(k => caches.delete(k)))).then(() => self.clients.claim())); });
self.addEventListener('fetch', e => {
  const r = e.request; if (r.method !== 'GET') return;
  const u = new URL(r.url); if (u.origin !== location.origin) return;
  const pic = /\.(jpg|jpeg|png|webp|woff2)$/i.test(u.pathname);
  if (pic) { e.respondWith(caches.match(r).then(hit => hit || fetch(r).then(res => { if (res.ok) { const cp = res.clone(); caches.open(C).then(c => c.put(r, cp)); } return res; }))); return; }
  if (u.pathname.endsWith('/version.json')) return;   // always the network (the update check)
  e.respondWith(fetch(r, { cache: 'no-cache' }).then(res => { if (res.ok && (u.pathname.startsWith('/m/') || /games(-data)?\.js(on)?$|catalog\.json$|soon\.js$/.test(u.pathname))) { const cp = res.clone(); caches.open(C).then(c => c.put(r, cp)); } return res; })
    .catch(() => caches.match(r).then(hit => hit || caches.match('index.html'))));
});
self.addEventListener('notificationclick', e => { e.notification.close(); const hash = (e.notification.data && e.notification.data.hash) || '';
  e.waitUntil(self.clients.matchAll({ type: 'window', includeUncontrolled: true }).then(cs => { const c = cs.find(x => x.url.includes('/m/'));
    if (c) { c.postMessage({ hash }); return c.focus(); } return self.clients.openWindow('./' + hash); })); });
