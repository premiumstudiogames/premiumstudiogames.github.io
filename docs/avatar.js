// Premium Games · your account's picture (the computer app and the phone app). One small square JPEG per account, kept in
// Firestore (avatars/{uid}: anyone signed in can see it, only you change it) and on this device, so it shows at once.
import { getApp } from "https://www.gstatic.com/firebasejs/10.12.2/firebase-app.js";
import { getAuth, onAuthStateChanged } from "https://www.gstatic.com/firebasejs/10.12.2/firebase-auth.js";
import { getFirestore, doc, getDoc, setDoc, deleteDoc, serverTimestamp } from "https://www.gstatic.com/firebasejs/10.12.2/firebase-firestore.js";

const KEY = uid => 'pg-av-' + uid;
const subs = new Set();
let cur = { uid: '', img: '' };
export const avatarOf = uid => { try { return uid ? JSON.parse(localStorage.getItem(KEY(uid)) || '""') : ''; } catch (e) { return ''; } };
export const myAvatar = () => cur.img;
export function onAvatar(f) { subs.add(f); f(cur.img, cur.uid); return () => subs.delete(f); }
function put(uid, img) { try { if (img) localStorage.setItem(KEY(uid), JSON.stringify(img)); else localStorage.removeItem(KEY(uid)); } catch (e) {} if (uid === cur.uid) { cur.img = img; subs.forEach(f => { try { f(img, uid); } catch (e) {} }); } }
// pick a picture on this device: cut to a centred square and made small (192 px, under 55 KB)
export function pickPicture() {
  return new Promise(res => {
    const inp = document.createElement('input'); inp.type = 'file'; inp.accept = 'image/*'; inp.style.display = 'none'; document.body.appendChild(inp);
    inp.onchange = () => { const f = inp.files && inp.files[0]; inp.remove(); if (!f) return res(null);
      const url = URL.createObjectURL(f), im = new Image();
      im.onload = () => { const S = 192, c = document.createElement('canvas'); c.width = c.height = S; const x = c.getContext('2d'), s = Math.min(im.naturalWidth, im.naturalHeight);
        x.fillStyle = '#0d1116'; x.fillRect(0, 0, S, S); x.imageSmoothingQuality = 'high';
        x.drawImage(im, (im.naturalWidth - s) / 2, (im.naturalHeight - s) / 2, s, s, 0, 0, S, S); URL.revokeObjectURL(url);
        let q = .9, d = c.toDataURL('image/jpeg', q); while (d.length > 55000 && q > .3) { q -= .1; d = c.toDataURL('image/jpeg', q); } res(d.length <= 55000 ? d : null); };
      im.onerror = () => { URL.revokeObjectURL(url); res(null); }; im.src = url; };
    addEventListener('focus', () => setTimeout(() => { if (inp.isConnected && !(inp.files && inp.files.length)) { inp.remove(); res(null); } }, 800), { once: true });
    inp.click();
  });
}
const fs = () => getFirestore(getApp());
// save (or remove: img empty) the signed-in account's picture
export async function setAvatar(img) {
  const u = getAuth(getApp()).currentUser; if (!u) throw new Error('سجّل دخولك أول');
  if (img) await setDoc(doc(fs(), 'avatars', u.uid), { img, at: serverTimestamp() }); else await deleteDoc(doc(fs(), 'avatars', u.uid));
  put(u.uid, img || '');
}
export async function fetchAvatar(uid) { try { const d = await getDoc(doc(fs(), 'avatars', uid)); const img = d.exists() ? String(d.data().img || '') : ''; put(uid, img); return img; } catch (e) { return avatarOf(uid); } }
// follows who is signed in: their picture at once from this device, then the saved one
export function startAvatars() {
  let app; try { app = getApp(); } catch (e) { setTimeout(startAvatars, 500); return; }
  onAuthStateChanged(getAuth(app), u => { cur = { uid: u ? u.uid : '', img: u ? avatarOf(u.uid) : '' }; subs.forEach(f => { try { f(cur.img, cur.uid); } catch (e) {} }); if (u) fetchAvatar(u.uid); });
}
