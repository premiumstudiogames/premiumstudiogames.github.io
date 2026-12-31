// Firestore rules tests (run in CI with the emulator)
import { initializeTestEnvironment, assertSucceeds, assertFails } from '@firebase/rules-unit-testing';
import { readFileSync } from 'fs';
import { doc, setDoc, getDoc, getDocs, collection, collectionGroup, writeBatch, serverTimestamp, updateDoc, increment, query, where, deleteDoc } from 'firebase/firestore';
const env = await initializeTestEnvironment({ projectId: 'premium-studio-test', firestore: { rules: readFileSync('firestore.rules', 'utf8'), host: '127.0.0.1', port: 8080 } });
let failed = 0; const ok = async (name, p) => { try { await p; console.log('PASS', name); } catch (e) { failed++; console.log('FAIL', name, e.message.slice(0, 300)); } };
await env.withSecurityRulesDisabled(async c => {
  const d = c.firestore();
  for (const [u, n] of [['A', 'alice'], ['B', 'bob'], ['C', 'carl']]) await setDoc(doc(d, 'users', u), { pid: '000000000' + u.charCodeAt(0) % 10, username: n, name: n, coins: 1000 });
  await setDoc(doc(d, 'users/A/friends/B'), { username: 'bob', status: 'ok' }); await setDoc(doc(d, 'users/B/friends/A'), { username: 'alice', status: 'ok' });
  await setDoc(doc(d, 'users/A/library/blockfall__gold'), { game: 'blockfall', edition: 'gold', status: 'granted', price: 0 });
  await setDoc(doc(d, 'users/A/play/blockfall'), { game: 'blockfall', minutes: 65 });
  for (let i = 1; i <= 5; i++) await setDoc(doc(d, `users/C/cards/blockfall_${i}`), { game: 'blockfall', count: 1, via: 'drop' });
});
const A = env.authenticatedContext('A').firestore(), B = env.authenticatedContext('B').firestore(), C = env.authenticatedContext('C').firestore();
const ADM = env.authenticatedContext('ADMIN', { email: 'abdullra7manx@gmail.com', email_verified: true }).firestore();
// gifts
await ok('gift to a friend', assertSucceeds(setDoc(doc(A, 'users/A/gifts/g1'), { to: 'B', toName: 'bob', game: 'blockfall', edition: 'std', price: 39.99, status: 'pending', at: serverTimestamp() })));
await ok('no gift to a stranger', assertFails(setDoc(doc(A, 'users/A/gifts/g2'), { to: 'C', toName: 'carl', game: 'blockfall', edition: 'std', price: 39.99, status: 'pending', at: serverTimestamp() })));
await ok('no gift at a wrong price', assertFails(setDoc(doc(A, 'users/A/gifts/g3'), { to: 'B', toName: 'bob', game: 'blockfall', edition: 'std', price: 1, status: 'pending', at: serverTimestamp() })));
await ok('studio sends the gift', assertSucceeds((async () => { const b = writeBatch(ADM); b.set(doc(ADM, 'users/B/library/blockfall__std'), { game: 'blockfall', edition: 'std', price: 0, status: 'granted', at: serverTimestamp(), from: 'alice' }); b.update(doc(ADM, 'users/A/gifts/g1'), { status: 'sent', sentAt: serverTimestamp() }); await b.commit(); })()));
// family
await ok('owner shares with a friend', assertSucceeds(setDoc(doc(A, 'families/A'), { members: ['B'], names: { B: 'bob' } })));
await ok('family member reads the shared library', assertSucceeds(getDocs(collection(B, 'users/A/library'))));
await ok('others cannot read it', assertFails(getDocs(collection(C, 'users/A/library'))));
await ok('max 5 members', assertFails(setDoc(doc(A, 'families/A'), { members: ['1', '2', '3', '4', '5', '6'], names: {} })));
// card drops
const drop = (db, n) => { const b = writeBatch(db); b.set(doc(db, 'users/A/cardDrops/blockfall'), { n }); b.set(doc(db, `users/A/cards/blockfall_${n}`), { game: 'blockfall', count: 1, via: 'drop' }); return b.commit(); };
await ok('card drop after 30 min', assertSucceeds(drop(A, 1)));
await ok('second drop after 60 min', assertSucceeds(drop(A, 2)));
await ok('no third drop before 90 min', assertFails(drop(A, 3)));
await ok('cannot give yourself cards', assertFails(setDoc(doc(A, 'users/A/cards/blockfall_4'), { game: 'blockfall', count: 5, via: 'buy', lastTrade: 'x' })));
// market: A lists a card, B buys
await ok('list a card', assertSucceeds((async () => { const b = writeBatch(A); b.set(doc(A, 'listings/L1'), { seller: 'A', sellerName: 'alice', card: 'blockfall_1', game: 'blockfall', price: 250, status: 'open', at: serverTimestamp() });
  b.update(doc(A, 'users/A/cards/blockfall_1'), { count: 0, via: 'list', lastTrade: 'L1' }); await b.commit(); })()));
await ok('cannot list a card you do not have', assertFails((async () => { const b = writeBatch(A); b.set(doc(A, 'listings/L9'), { seller: 'A', sellerName: 'alice', card: 'blockfall_5', game: 'blockfall', price: 1, status: 'open', at: serverTimestamp() });
  b.set(doc(A, 'users/A/cards/blockfall_5'), { game: 'blockfall', count: 0, via: 'list', lastTrade: 'L9' }); await b.commit(); })()));
const buy = (db, me, extra) => { const b = writeBatch(db); b.update(doc(db, 'listings/L1'), { status: 'sold', buyer: me, soldAt: serverTimestamp() });
  b.update(doc(db, `users/${me}`), { coins: 1000 - 250 + (extra || 0), lastTrade: 'L1' }); b.update(doc(db, 'users/A'), { coins: 1000 + 250, lastSale: 'L1' });
  b.set(doc(db, `users/${me}/cards/blockfall_1`), { game: 'blockfall', count: 1, via: 'buy', lastTrade: 'L1' }); return b.commit(); };
await ok('cannot buy cheaper than the price', assertFails(buy(B, 'B', 100)));
await ok('buy a card', assertSucceeds(buy(B, 'B')));
await ok('cannot buy it twice', assertFails(buy(C, 'C')));
await ok('cannot just raise your coins', assertFails(updateDoc(doc(B, 'users/B'), { coins: 999999, lastTrade: 'L1' })));
// cancel
await ok('list another and take it back', assertSucceeds((async () => {
  let b = writeBatch(A); b.set(doc(A, 'listings/L2'), { seller: 'A', sellerName: 'alice', card: 'blockfall_2', game: 'blockfall', price: 10, status: 'open', at: serverTimestamp() }); b.update(doc(A, 'users/A/cards/blockfall_2'), { count: 0, via: 'list', lastTrade: 'L2' }); await b.commit();
  b = writeBatch(A); b.update(doc(A, 'listings/L2'), { status: 'cancelled' }); b.update(doc(A, 'users/A/cards/blockfall_2'), { count: 1, via: 'cancel', lastTrade: 'L2' }); await b.commit(); })()));
// the way the store does it: seller paid with increment(), family found with a query
await ok('buy with increment (store code)', assertSucceeds((async () => {
  let b = writeBatch(A); b.set(doc(A, 'listings/L3'), { seller: 'A', sellerName: 'alice', card: 'blockfall_2', game: 'blockfall', price: 40, status: 'open', at: serverTimestamp() }); b.update(doc(A, 'users/A/cards/blockfall_2'), { count: 0, via: 'list', lastTrade: 'L3' }); await b.commit();
  const bal = (await getDoc(doc(B, 'users/B'))).data().coins;
  b = writeBatch(B); b.update(doc(B, 'listings/L3'), { status: 'sold', buyer: 'B', soldAt: serverTimestamp() }); b.update(doc(B, 'users/B'), { coins: bal - 40, lastTrade: 'L3' });
  b.update(doc(B, 'users/A'), { coins: increment(40), lastSale: 'L3' }); b.set(doc(B, 'users/B/cards/blockfall_2'), { game: 'blockfall', count: 1, via: 'buy', lastTrade: 'L3' }); await b.commit(); })()));
await ok('family query by member', assertSucceeds(getDocs(query(collection(B, 'families'), where('members', 'array-contains', 'B')))));
// badge
const craft = db => { const b = writeBatch(db); for (let i = 1; i <= 5; i++) b.update(doc(db, `users/C/cards/blockfall_${i}`), { count: 0, via: 'craft' }); b.set(doc(db, 'users/C/badges/blockfall'), { level: 1, at: serverTimestamp() }); return b.commit(); };
await ok('craft a badge from a full set', assertSucceeds(craft(C)));
await ok('no badge without cards', assertFails((async () => { const b = writeBatch(C); b.set(doc(C, 'users/C/badges/blockfall'), { level: 2, at: serverTimestamp() }); await b.commit(); })()));
// voice calls
await ok('call a friend', assertSucceeds(setDoc(doc(A, 'calls/K1'), { host: 'A', members: ['A', 'B'], names: { A: 'alice', B: 'bob' }, kind: 'voice', game: '', in: ['A'], status: 'live', at: serverTimestamp() })));
await ok('cannot call a stranger', assertFails(setDoc(doc(A, 'calls/K2'), { host: 'A', members: ['A', 'C'], names: {}, kind: 'voice', game: '', in: ['A'], status: 'live', at: serverTimestamp() })));
await ok('friend sees the call', assertSucceeds(getDocs(query(collection(B, 'calls'), where('members', 'array-contains', 'B')))));
await ok('stranger cannot see it', assertFails(getDoc(doc(C, 'calls/K1'))));
await ok('friend joins', assertSucceeds(updateDoc(doc(B, 'calls/K1'), { in: ['A', 'B'] })));
await ok('cannot add someone else', assertFails(updateDoc(doc(B, 'calls/K1'), { in: ['A', 'B', 'C'] })));
await ok('send a handshake', assertSucceeds(setDoc(doc(B, 'calls/K1/sig/s1'), { from: 'B', to: 'A', type: 'offer', data: '{}', at: serverTimestamp() })));
await ok('only the receiver reads it', assertSucceeds(getDocs(query(collection(A, 'calls/K1/sig'), where('to', '==', 'A')))));
await ok('outsider cannot send', assertFails(setDoc(doc(C, 'calls/K1/sig/s2'), { from: 'C', to: 'A', type: 'offer', data: '{}', at: serverTimestamp() })));
await ok('hang up', assertSucceeds(updateDoc(doc(A, 'calls/K1'), { status: 'ended', in: ['B'] })));
// workshop
await ok('upload a world', assertSucceeds((async () => { const b = writeBatch(A); b.set(doc(A, 'workshop/W1'), { game: 'blockfall', author: 'A', authorName: 'alice', title: 'قلعة', desc: '', mode: 'c', parts: 1, size: 10, subs: 0, at: serverTimestamp() }); b.set(doc(A, 'workshop/W1/parts/0'), { d: 'abc' }); await b.commit(); })()));
await ok('cannot add parts to someone else\'s world', assertFails(setDoc(doc(B, 'workshop/W1/parts/1'), { d: 'x' })));
await ok('subscribe counts +1', assertSucceeds(updateDoc(doc(B, 'workshop/W1'), { subs: increment(1) })));
await ok('cannot fake many subscribers', assertFails(updateDoc(doc(B, 'workshop/W1'), { subs: 99 })));
await ok('others read the world', assertSucceeds(getDoc(doc(C, 'workshop/W1/parts/0'))));
// devices and sign out everywhere
await ok('register a device', assertSucceeds(setDoc(doc(A, 'users/A/devices/d1'), { name: 'Windows', first: serverTimestamp(), last: serverTimestamp() })));
await ok('sign out everywhere', assertSucceeds(setDoc(doc(A, 'users/A/meta/security'), { signOutBefore: serverTimestamp() })));
await ok('nobody else sees your devices', assertFails(getDocs(collection(B, 'users/A/devices'))));
// developers' project library (BLOCKFALL Developer edition)
await env.withSecurityRulesDisabled(async c => { const d = c.firestore();
  await setDoc(doc(d, 'users/A/library/blockfall__dev'), { game: 'blockfall', edition: 'dev', status: 'granted', price: 0 });
  await setDoc(doc(d, 'users/B/library/blockfall__dev'), { game: 'blockfall', edition: 'dev', status: 'granted', price: 0 }); });
const proj = (o) => Object.assign({ kind: 'dungeon', key: 'k', name: 'مشروع', desc: '', data: '{}', ver: '00.00.69', byName: 'alice', updated: new Date(), public: false, ownerId: 'A', ownerName: 'alice', members: { A: { name: 'alice', role: 'owner' } }, memberIds: ['A'], rev: 1, created: new Date() }, o);
await ok('developer saves a project', assertSucceeds(setDoc(doc(A, 'bfDevProjects/p1'), proj())));
await ok('non-developer cannot save projects', assertFails(setDoc(doc(C, 'bfDevProjects/p2'), proj({ ownerId: 'C', memberIds: ['C'], members: { C: { name: 'carl', role: 'owner' } } }))));
await ok('cannot create a project for someone else', assertFails(setDoc(doc(A, 'bfDevProjects/p3'), proj({ ownerId: 'B', memberIds: ['B'] }))));
await ok('private project hidden from others', assertFails(getDoc(doc(B, 'bfDevProjects/p1'))));
await ok('member adds a developer', assertSucceeds(updateDoc(doc(A, 'bfDevProjects/p1'), { 'members.B': { name: 'bob', role: 'editor' }, memberIds: ['A', 'B'] })));
await ok('member reads and edits it', assertSucceeds((async () => { await getDoc(doc(B, 'bfDevProjects/p1')); await updateDoc(doc(B, 'bfDevProjects/p1'), { data: '{"x":1}', rev: 2, updated: new Date() }); })()));
await ok('member cannot remove the owner', assertFails(updateDoc(doc(B, 'bfDevProjects/p1'), { memberIds: ['B'] })));
await ok('member cannot take ownership', assertFails(updateDoc(doc(B, 'bfDevProjects/p1'), { ownerId: 'B' })));
await ok('member cannot delete', assertFails(deleteDoc(doc(B, 'bfDevProjects/p1'))));
await ok('max 20 developers', assertFails(updateDoc(doc(A, 'bfDevProjects/p1'), { memberIds: ['A', 'B', ...Array.from({ length: 19 }, (_, i) => 'x' + i)] })));
await ok('member can leave', assertSucceeds(updateDoc(doc(B, 'bfDevProjects/p1'), { memberIds: ['A'] })));
await ok('public project visible to everyone signed in', assertSucceeds((async () => { await updateDoc(doc(A, 'bfDevProjects/p1'), { public: true }); await getDocs(query(collection(C, 'bfDevProjects'), where('public', '==', true))); })()));
await ok('project list by member', assertSucceeds(getDocs(query(collection(A, 'bfDevProjects'), where('memberIds', 'array-contains', 'A')))));
await ok('owner deletes', assertSucceeds(deleteDoc(doc(A, 'bfDevProjects/p1'))));
// BLOCKFALL official content
const anon = env.unauthenticatedContext().firestore();
const ptr = (by) => ({ rev: 1, parts: 1, ver: '00.00.72', seq: 1, top: 1, hist: [], by: 'x', byId: by, at: new Date(), note: 'n', size: 10 });
await ok('studio publishes official content', assertSucceeds((async () => { await setDoc(doc(ADM, 'bfOfficial/blockfall_r1_0'), { data: '{}', rev: 1, i: 0 }); await setDoc(doc(ADM, 'bfOfficial/blockfall'), ptr('ADMIN')); })()));
await ok('anyone reads it without signing in', assertSucceeds((async () => { await getDoc(doc(anon, 'bfOfficial/blockfall')); await getDoc(doc(anon, 'bfOfficial/blockfall_r1_0')); })()));
await ok('a developer who is not a publisher cannot publish', assertFails(setDoc(doc(A, 'bfOfficial/blockfall'), ptr('A'))));
await ok('studio adds a publisher', assertSucceeds(setDoc(doc(ADM, 'settings/bfPublishers'), { uids: ['B'] })));
await ok('players cannot add themselves', assertFails(setDoc(doc(A, 'settings/bfPublishers'), { uids: ['A', 'B'] })));
await ok('publisher publishes', assertSucceeds((async () => { await setDoc(doc(B, 'bfOfficial/blockfall_r2_0'), { data: 'x'.repeat(1000), rev: 2, i: 0 }); await setDoc(doc(B, 'bfOfficial/blockfall'), Object.assign(ptr('B'), { rev: 2 })); })()));
await ok('part name must match its rev', assertFails(setDoc(doc(B, 'bfOfficial/blockfall_r9_0'), { data: '', rev: 3, i: 0 })));
await ok('part max 700 KB', assertFails(setDoc(doc(B, 'bfOfficial/blockfall_r3_0'), { data: 'x'.repeat(700001), rev: 3, i: 0 })));
await ok('official content is never deleted', assertFails(deleteDoc(doc(ADM, 'bfOfficial/blockfall_r1_0'))));
// sales
await ok('players cannot start a sale', assertFails(setDoc(doc(A, 'sales/blockfall'), { pct: 50, ends: new Date(Date.now() + 864e5), title: '', at: serverTimestamp() })));
await ok('no sale price without a sale', assertFails(setDoc(doc(B, 'users/B/library/last-recording__std'), { game: 'last-recording', edition: 'std', price: 69.99 * 75 / 100, status: 'pending', sale: true, at: serverTimestamp() })));
await ok('studio starts a sale', assertSucceeds(setDoc(doc(ADM, 'sales/last-recording'), { pct: 25, ends: new Date(Date.now() + 864e5), title: 'عرض', at: serverTimestamp() })));
await ok('anyone sees sales', assertSucceeds(getDoc(doc(env.unauthenticatedContext().firestore(), 'sales/last-recording'))));
await ok('buy at the sale price', assertSucceeds(setDoc(doc(B, 'users/B/library/last-recording__std'), { game: 'last-recording', edition: 'std', price: 69.99 * (100 - 25) / 100, status: 'pending', sale: true, at: serverTimestamp() })));
await ok('not below the sale price', assertFails(setDoc(doc(C, 'users/C/library/last-recording__std'), { game: 'last-recording', edition: 'std', price: 1, status: 'pending', sale: true, at: serverTimestamp() })));
await ok('sale over: no sale price', assertFails((async () => { await env.withSecurityRulesDisabled(c => setDoc(doc(c.firestore(), 'sales/last-recording'), { pct: 25, ends: new Date(Date.now() - 1000), title: '', at: new Date() }));
  await setDoc(doc(C, 'users/C/library/last-recording__std'), { game: 'last-recording', edition: 'std', price: 69.99 * 75 / 100, status: 'pending', sale: true, at: serverTimestamp() }); })()));
await ok('sale over 90% refused', assertFails(setDoc(doc(ADM, 'sales/blockfall'), { pct: 95, ends: new Date(Date.now() + 864e5), title: '', at: serverTimestamp() })));
// install on your PC from your phone
await ok('ask your PC to install a game', assertSucceeds(setDoc(doc(A, 'users/A/meta/remote'), { install: 'blockfall--gold', at: serverTimestamp() })));
await ok('the request must name a real edition', assertFails(setDoc(doc(A, 'users/A/meta/remote'), { install: 'blockfall--free', at: serverTimestamp() })));
await ok('nobody can ask your PC to install', assertFails(setDoc(doc(B, 'users/A/meta/remote'), { install: 'blockfall--gold', at: serverTimestamp() })));
// Premium Plus
const soon = d => new Date(Date.now() + d * 864e5);
await ok('plus: ask for a subscription at its price', assertSucceeds(setDoc(doc(C, 'users/C/plusOrders/o1'), { tier: 'essential', months: 12, price: 79.99, status: 'pending', at: serverTimestamp() })));
await ok('plus: not at a wrong price', assertFails(setDoc(doc(C, 'users/C/plusOrders/o2'), { tier: 'premium', months: 12, price: 1, status: 'pending', at: serverTimestamp() })));
await ok('plus: no made-up plan', assertFails(setDoc(doc(C, 'users/C/plusOrders/o3'), { tier: 'gold', months: 2, price: 1, status: 'pending', at: serverTimestamp() })));
await ok('plus: player cannot turn it on', assertFails(setDoc(doc(C, 'users/C/meta/plus'), { tier: 'premium', until: soon(365) })));
await ok('plus: player cannot mark the order paid', assertFails(updateDoc(doc(C, 'users/C/plusOrders/o1'), { status: 'active' })));
await ok('plus: studio sets the games', assertSucceeds(setDoc(doc(ADM, 'config/plus'), { monthly: ['last-recording__std'], catalog: { 'blockfall__std': 'extra', 'last-recording__gold': 'extra', 'blockfall__gold': 'premium' }, discount: 10, at: serverTimestamp() })));
await ok('plus: player cannot change the games', assertFails(setDoc(doc(C, 'config/plus'), { monthly: ['blockfall__gold'], catalog: {}, discount: 90, at: serverTimestamp() })));
await ok('plus: no monthly game without a subscription', assertFails(setDoc(doc(C, 'users/C/library/last-recording__std'), { game: 'last-recording', edition: 'std', price: 0, status: 'plus', tier: 'essential', at: serverTimestamp() })));
await ok('plus: studio confirms and turns it on', assertSucceeds((async () => { const b = writeBatch(ADM); b.update(doc(ADM, 'users/C/plusOrders/o1'), { status: 'active', paidAt: serverTimestamp() }); b.set(doc(ADM, 'users/C/meta/plus'), { tier: 'essential', until: soon(365), since: serverTimestamp() }); await b.commit(); })()));
await ok('plus: member adds the monthly game', assertSucceeds(setDoc(doc(C, 'users/C/library/last-recording__std'), { game: 'last-recording', edition: 'std', price: 0, status: 'plus', tier: 'essential', at: serverTimestamp() })));
await ok('plus: essential cannot take catalog games', assertFails(setDoc(doc(C, 'users/C/library/blockfall__std'), { game: 'blockfall', edition: 'std', price: 0, status: 'plus', tier: 'extra', at: serverTimestamp() })));
await ok('plus: cannot pass a non-monthly game as monthly', assertFails(setDoc(doc(C, 'users/C/library/blockfall__std'), { game: 'blockfall', edition: 'std', price: 0, status: 'plus', tier: 'essential', at: serverTimestamp() })));
await ok('plus: member discount on a purchase', assertSucceeds(setDoc(doc(C, 'users/C/library/blockfall__gold'), { game: 'blockfall', edition: 'gold', price: 99.99 * (100 - 10) / 100, status: 'pending', plus: true, at: serverTimestamp() })));
await ok('plus: no member discount for non-members', assertFails(setDoc(doc(B, 'users/B/library/blockfall__gold'), { game: 'blockfall', edition: 'gold', price: 99.99 * (100 - 10) / 100, status: 'pending', plus: true, at: serverTimestamp() })));
await ok('plus: extra member takes a catalog game', assertSucceeds((async () => { await env.withSecurityRulesDisabled(c => setDoc(doc(c.firestore(), 'users/B/meta/plus'), { tier: 'extra', until: soon(30) }));
  await setDoc(doc(B, 'users/B/library/last-recording__gold'), { game: 'last-recording', edition: 'gold', price: 0, status: 'plus', tier: 'extra', at: serverTimestamp() }); })()));
await ok('plus: a game you already have is not taken again', assertFails(setDoc(doc(B, 'users/B/library/blockfall__std'), { game: 'blockfall', edition: 'std', price: 0, status: 'plus', tier: 'extra', at: serverTimestamp() })));
await ok('plus: extra cannot take premium-only games', assertFails(setDoc(doc(B, 'users/B/library/blockfall__gold'), { game: 'blockfall', edition: 'gold', price: 0, status: 'plus', tier: 'premium', at: serverTimestamp() })));
await ok('plus: ended subscription takes nothing', assertFails((async () => { await env.withSecurityRulesDisabled(c => setDoc(doc(c.firestore(), 'users/A/meta/plus'), { tier: 'premium', until: new Date(Date.now() - 1000) }));
  await setDoc(doc(A, 'users/A/library/last-recording__std'), { game: 'last-recording', edition: 'std', price: 0, status: 'plus', tier: 'essential', at: serverTimestamp() }); })()));
await ok('plus: anyone can see the plus games', assertSucceeds(getDoc(doc(env.unauthenticatedContext().firestore(), 'config/plus'))));
// chat between friends: replies, edits, read / typing
{ const cid = 'A_B';
  await ok('chat: a message with a reply', assertSucceeds(setDoc(doc(A, `chats/${cid}/msgs/m1`), { from: 'A', text: 'hi', kind: 'text', at: serverTimestamp(), reply: { id: 'x', from: 'B', name: 'bob', text: 'yo' } })));
  await ok('chat: the old shape still works', assertSucceeds(setDoc(doc(B, `chats/${cid}/msgs/m2`), { from: 'B', text: 'hey', kind: 'text', at: serverTimestamp() })));
  await ok('chat: edit your own message', assertSucceeds(updateDoc(doc(A, `chats/${cid}/msgs/m1`), { text: 'hello', edited: true })));
  await ok('chat: not someone else\'s', assertFails(updateDoc(doc(A, `chats/${cid}/msgs/m2`), { text: 'x', edited: true })));
  await ok('chat: a stranger cannot write', assertFails(setDoc(doc(C, `chats/A_C/msgs/m3`), { from: 'C', text: 'hi', kind: 'text', at: serverTimestamp() })));
  await ok('chat: read / typing', assertSucceeds(setDoc(doc(A, `chats/${cid}/state/A`), { read: serverTimestamp(), typing: serverTimestamp() })));
  await ok('chat: not for the other one', assertFails(setDoc(doc(A, `chats/${cid}/state/B`), { read: serverTimestamp() })));
  await ok('chat: the friend sees it', assertSucceeds(getDocs(collection(B, `chats/${cid}/state`))));
  await ok('chat: a stranger does not', assertFails(getDocs(collection(C, `chats/${cid}/state`)))); }
// groups
await env.withSecurityRulesDisabled(async c => { const d = c.firestore(); await setDoc(doc(d, 'users/D'), { username: 'dan' });
  await setDoc(doc(d, 'users/B/friends/C'), { username: 'carl', status: 'ok' }); await setDoc(doc(d, 'users/C/friends/B'), { username: 'bob', status: 'ok' }); });
{ const G = { name: 'squad', owner: 'A', members: ['A', 'B'], names: { A: 'alice', B: 'bob' }, color: 10, at: serverTimestamp() };
  await ok('group: made with a friend', assertSucceeds(setDoc(doc(A, 'groups/G1'), G)));
  await ok('group: not with a stranger', assertFails(setDoc(doc(A, 'groups/G2'), { ...G, members: ['A', 'C'], names: { A: 'alice', C: 'carl' } })));
  await ok('group: not for someone else', assertFails(setDoc(doc(A, 'groups/G3'), { ...G, owner: 'B', members: ['B', 'A'] })));
  await ok('group: members read it', assertSucceeds(getDoc(doc(B, 'groups/G1'))));
  await ok('group: others do not', assertFails(getDoc(doc(C, 'groups/G1'))));
  await ok('group: a member adds a friend of theirs', assertSucceeds(updateDoc(doc(B, 'groups/G1'), { members: ['A', 'B', 'C'], 'names.C': 'carl', added: 'C' })));
  await ok('group: not someone who is not their friend', assertFails(updateDoc(doc(B, 'groups/G1'), { members: ['A', 'B', 'C', 'D'], 'names.D': 'dan', added: 'D' })));
  await ok('group: a member writes', assertSucceeds(setDoc(doc(C, 'groups/G1/msgs/m1'), { from: 'C', name: 'carl', text: 'hey all', kind: 'text', at: serverTimestamp() })));
  await ok('group: an outsider does not', assertFails(setDoc(doc(env.authenticatedContext('D').firestore(), 'groups/G1/msgs/m2'), { from: 'D', name: 'dan', text: 'x', kind: 'text', at: serverTimestamp() })));
  await ok('group: the owner deletes any message', assertSucceeds(deleteDoc(doc(A, 'groups/G1/msgs/m1'))));
  await ok('group: a voice room for the group', assertSucceeds(setDoc(doc(B, 'calls/GV1'), { host: 'B', members: ['B', 'A', 'C'], names: {}, kind: 'group', group: 'G1', game: '', in: ['B'], status: 'live', at: serverTimestamp() })));
  await ok('group: not with other members', assertFails(setDoc(doc(B, 'calls/GV2'), { host: 'B', members: ['B', 'A'], names: {}, kind: 'group', group: 'G1', game: '', in: ['B'], status: 'live', at: serverTimestamp() })));
  await ok('group: someone joins the room', assertSucceeds(updateDoc(doc(C, 'calls/GV1'), { in: ['B', 'C'] })));
  await ok('group: a member leaves', assertSucceeds(updateDoc(doc(C, 'groups/G1'), { members: ['A', 'B'] })));
  await ok('group: cannot remove others', assertFails(updateDoc(doc(B, 'groups/G1'), { members: ['B'] })));
  await ok('group: the owner renames', assertSucceeds(updateDoc(doc(A, 'groups/G1'), { name: 'new name' })));
  await ok('group: a member does not rename', assertFails(updateDoc(doc(B, 'groups/G1'), { name: 'mine' })));
  await ok('group: the owner removes a member', assertSucceeds(updateDoc(doc(A, 'groups/G1'), { members: ['A'] })));
  await ok('group: the owner deletes it', assertSucceeds(deleteDoc(doc(A, 'groups/G1')))); }
// Premium Community servers
{ const SV = { name: 'Squad', desc: '', owner: 'A', members: ['A'], names: { A: 'alice' }, color: '#3fd46a', public: false, channels: [{ id: 'general', name: 'general', kind: 'text' }, { id: 'voice', name: 'Voice', kind: 'voice' }], at: serverTimestamp() };
  await ok('server: created by its owner', assertSucceeds(setDoc(doc(A, 'servers/S1'), SV)));
  await ok('server: not for someone else', assertFails(setDoc(doc(A, 'servers/S2'), { ...SV, owner: 'B', members: ['B'] })));
  await ok('server: a stranger does not read a private one', assertFails(getDoc(doc(C, 'servers/S1'))));
  await ok('server: no joining a private one without an invite', assertFails(updateDoc(doc(C, 'servers/S1'), { members: ['A', 'C'], names: { A: 'alice', C: 'carl' } })));
  await ok('server: a member makes an invite', assertSucceeds(setDoc(doc(A, 'invites/abc12345'), { sid: 'S1', by: 'A', at: serverTimestamp() })));
  await ok('server: a stranger cannot make one', assertFails(setDoc(doc(C, 'invites/zzz12345'), { sid: 'S1', by: 'C', at: serverTimestamp() })));
  await ok('server: join with the invite', assertSucceeds(updateDoc(doc(C, 'servers/S1'), { members: ['A', 'C'], names: { A: 'alice', C: 'carl' }, via: 'abc12345' })));
  await ok('server: members write in a channel', assertSucceeds(setDoc(doc(C, 'servers/S1/ch/general/msgs/m1'), { from: 'C', name: 'carl', text: 'hi', kind: 'text', at: serverTimestamp() })));
  await ok('server: strangers do not', assertFails(setDoc(doc(B, 'servers/S1/ch/general/msgs/m2'), { from: 'B', name: 'bob', text: 'hi', kind: 'text', at: serverTimestamp() })));
  await ok('server: a reaction', assertSucceeds(updateDoc(doc(A, 'servers/S1/ch/general/msgs/m1'), { rx: { '🔥': ['A'] } })));
  await ok('server: voice channel room', assertSucceeds(setDoc(doc(A, 'calls/SV1'), { host: 'A', members: ['A', 'C'], names: {}, kind: 'server', group: 'S1/voice', game: '', in: ['A'], status: 'live', at: serverTimestamp() })));
  await ok('server: not a room for others', assertFails(setDoc(doc(B, 'calls/SV2'), { host: 'B', members: ['B', 'A'], names: {}, kind: 'server', group: 'S1/voice', game: '', in: ['B'], status: 'live', at: serverTimestamp() })));
  await ok('server: a member does not rename it', assertFails(updateDoc(doc(C, 'servers/S1'), { name: 'mine' })));
  await ok('server: the owner makes it public', assertSucceeds(updateDoc(doc(A, 'servers/S1'), { public: true })));
  await ok('server: anyone joins a public one', assertSucceeds(updateDoc(doc(B, 'servers/S1'), { members: ['A', 'C', 'B'], names: { A: 'alice', C: 'carl', B: 'bob' } })));
  await ok('server: a member leaves', assertSucceeds(updateDoc(doc(B, 'servers/S1'), { members: ['A', 'C'] })));
  await ok('server: the owner deletes it', assertSucceeds(deleteDoc(doc(A, 'servers/S1')))); }
// Premium Cloud: games published from Premium Engine, team projects
{ const g0 = { owner: 'A', ownerName: 'alice', team: { A: 'owner' }, teamIds: ['A'], status: 'draft', createdAt: serverTimestamp() };
  await ok('pc: a developer takes a game name', assertSucceeds(setDoc(doc(A, 'pc_games/my-game'), g0)));
  await ok('pc: nobody else takes it', assertFails(setDoc(doc(B, 'pc_games/my-game'), { ...g0, owner: 'B', team: { B: 'owner' } })));
  await ok('pc: not a bad name', assertFails(setDoc(doc(A, 'pc_games/My Game'), g0)));
  const page = { title: 'لعبتي', titleEn: 'My Game', editions: [{ id: 'std', name: 'My Game', price: 4.99 }, { id: 'demo', name: 'Demo', price: 0 }], prices: { std: 4.99, demo: 0 }, team: { A: 'owner', B: 'admin' }, teamIds: ['A', 'B'], status: 'published', latest: '00.00.01', free: false };
  await ok('pc: the owner publishes the store page', assertSucceeds(updateDoc(doc(A, 'pc_games/my-game'), page)));
  await ok('pc: an admin of its team updates it', assertSucceeds(updateDoc(doc(B, 'pc_games/my-game'), { sub: 'جديد' })));
  await ok('pc: an outsider does not', assertFails(updateDoc(doc(C, 'pc_games/my-game'), { sub: 'x' })));
  await ok('pc: the owner stays the owner', assertFails(updateDoc(doc(B, 'pc_games/my-game'), { owner: 'B' })));
  const ver = { version: '00.00.01', object: 'builds/my-game/00.00.01/g.zip', sha256: 'x', size: 1, by: 'A', at: serverTimestamp(), review: { state: 'approved', auto: true, checks: [] } };
  await ok('pc: a version approved by the automatic review', assertSucceeds(setDoc(doc(A, 'pc_games/my-game/versions/00.00.01'), ver)));
  await ok('pc: an outsider adds no version', assertFails(setDoc(doc(C, 'pc_games/my-game/versions/00.00.02'), { ...ver, version: '00.00.02', by: 'C' })));
  await ok('pc: anyone sees published games', assertSucceeds(getDoc(doc(env.unauthenticatedContext().firestore(), 'pc_games/my-game'))));
  await ok('pc: a player gets the free demo', assertSucceeds(setDoc(doc(C, 'users/C/library/my-game__demo'), { game: 'my-game', edition: 'demo', price: 0, status: 'free', at: serverTimestamp() })));
  await ok('pc: a player orders the full game at its price', assertSucceeds(setDoc(doc(C, 'users/C/library/my-game__std'), { game: 'my-game', edition: 'std', price: 4.99, status: 'pending', at: serverTimestamp() })));
  await ok('pc: not at another price', assertFails(setDoc(doc(B, 'users/B/library/my-game__std'), { game: 'my-game', edition: 'std', price: 1, status: 'pending', at: serverTimestamp() })));
  await ok('pc: not an edition it does not sell', assertFails(setDoc(doc(B, 'users/B/library/my-game__gold'), { game: 'my-game', edition: 'gold', price: 0, status: 'free', at: serverTimestamp() })));
  const p0 = { name: 'Team', owner: 'A', members: { A: { role: 'owner', name: 'alice' } }, memberIds: ['A'], head: 0, createdAt: serverTimestamp() };
  await ok('pc: a team project', assertSucceeds(setDoc(doc(A, 'pc_projects/tp1'), p0)));
  await ok('pc: the owner adds a developer and a tester', assertSucceeds(updateDoc(doc(A, 'pc_projects/tp1'), { members: { A: { role: 'owner', name: 'alice' }, B: { role: 'developer', name: 'bob' }, C: { role: 'tester', name: 'carl' } }, memberIds: ['A', 'B', 'C'] })));
  const submit = (db, by, n) => { const b = writeBatch(db); b.set(doc(db, `pc_projects/tp1/changes/${n}`), { n, by, name: by, message: 'm', files: [], at: serverTimestamp() }); b.update(doc(db, 'pc_projects/tp1'), { head: n }); return b.commit(); };
  await ok('pc: a developer submits change 1', assertSucceeds(submit(B, 'B', 1)));
  await ok('pc: nobody takes change 1 again', assertFails(submit(A, 'A', 1)));
  await ok('pc: the head moves by one only', assertFails(submit(A, 'A', 5)));
  await ok('pc: a tester does not submit', assertFails(submit(C, 'C', 2)));
  await ok('pc: a tester reads the changes', assertSucceeds(getDoc(doc(C, 'pc_projects/tp1/changes/1'))));
  await ok('pc: an outsider does not', assertFails(getDoc(doc(env.authenticatedContext('D').firestore(), 'pc_projects/tp1/changes/1'))));
  await ok('pc: a developer locks a file', assertSucceeds(setDoc(doc(B, 'pc_projects/tp1/locks/f1'), { path: 'Content/x.json', uid: 'B', name: 'bob', at: serverTimestamp() })));
  await ok('pc: nobody else takes the lock', assertFails(setDoc(doc(A, 'pc_projects/tp1/locks/f1'), { path: 'Content/x.json', uid: 'A', name: 'alice', at: serverTimestamp() })));
  await ok('pc: a tester does not release it', assertFails(deleteDoc(doc(C, 'pc_projects/tp1/locks/f1'))));
  await ok('pc: the owner releases it', assertSucceeds(deleteDoc(doc(A, 'pc_projects/tp1/locks/f1'))));
  await ok('pc: a developer does not change the team', assertFails(updateDoc(doc(B, 'pc_projects/tp1'), { members: { A: { role: 'owner', name: 'alice' }, B: { role: 'owner', name: 'bob' } }, memberIds: ['A', 'B'] }))); }
// existing features still work
await ok('player still adds a demo', assertSucceeds(setDoc(doc(B, 'users/B/library/last-recording__demo'), { game: 'last-recording', edition: 'demo', price: 0, status: 'free', at: serverTimestamp() })));
await ok('player adds the free BLOCKFALL on Premium Engine', assertSucceeds(setDoc(doc(B, 'users/B/library/blockfall-pge__std'), { game: 'blockfall-pge', edition: 'std', price: 0, status: 'free', at: serverTimestamp() })));
await ok('but not as a paid-for item', assertFails(setDoc(doc(B, 'users/B/library/blockfall-pge__std'), { game: 'blockfall-pge', edition: 'std', price: 0, status: 'paid', at: serverTimestamp() })));
await ok('player still renames', assertSucceeds(updateDoc(doc(B, 'users/B'), { name: 'Bobby' })));
// licenses: only the group grants them; you see only yours; you mark the notice seen
await ok('admin grants the programmer license', assertSucceeds(setDoc(doc(ADM, 'licenses/A'), { programmer: { at: serverTimestamp() } })));
await ok('a player cannot grant himself a license', assertFails(setDoc(doc(B, 'licenses/B'), { programmer: { at: serverTimestamp() } })));
await ok('the owner sees his licenses', assertSucceeds(getDoc(doc(A, 'licenses/A'))));
await ok('others cannot see them', assertFails(getDoc(doc(B, 'licenses/A'))));
await ok('the owner marks the notice seen', assertSucceeds(setDoc(doc(A, 'licseen/A'), { programmer: true }, { merge: true })));
await ok('not for someone else', assertFails(setDoc(doc(B, 'licseen/A'), { programmer: true })));
// the partner portal: its team (staff/{uid} perms), the studio's own games' pages in the database, the log
{ const D = env.authenticatedContext('D').firestore(), E = env.authenticatedContext('E').firestore();
  await ok('portal: the owner adds a member who may edit store pages', assertSucceeds(setDoc(doc(ADM, 'staff/D'), { perms: ['store'], name: 'dana', username: 'dana', by: 'ADMIN', at: serverTimestamp() })));
  await ok('portal: and one who handles orders', assertSucceeds(setDoc(doc(ADM, 'staff/E'), { perms: ['orders'], name: 'ed', username: 'ed', by: 'ADMIN', at: serverTimestamp() })));
  await ok('portal: no unknown permission', assertFails(setDoc(doc(ADM, 'staff/C'), { perms: ['god'], name: 'c', username: 'c', by: 'ADMIN', at: serverTimestamp() })));
  await ok('portal: a member does not add people', assertFails(setDoc(doc(D, 'staff/C'), { perms: ['all'], name: 'c', username: 'c', by: 'D', at: serverTimestamp() })));
  await ok('portal: a member does not raise his own permissions', assertFails(setDoc(doc(D, 'staff/D'), { perms: ['all'], name: 'dana', username: 'dana', by: 'D', at: serverTimestamp() })));
  await ok('portal: a member reads his own entry', assertSucceeds(getDoc(doc(D, 'staff/D'))));
  const page = { official: true, owner: 'D', team: { D: 'owner' }, status: 'published', title: 'BLOCK I', titleEn: 'BLOCK I', editions: [{ id: 'demo', name: 'Demo', price: 0 }, { id: 'std', name: 'BLOCK I', price: 29.99 }, { id: 'gold', name: 'Gold', price: 99.99 }], prices: { demo: 0, std: 29.99, gold: 99.99 }, updatedAt: serverTimestamp() };
  await ok('portal: a store editor moves an official game into the database', assertSucceeds(setDoc(doc(D, 'pc_games/blockfall'), page)));
  await ok('portal: a player cannot take an official name', assertFails(setDoc(doc(B, 'pc_games/blocki-cpp'), { owner: 'B', team: { B: 'owner' }, status: 'draft' })));
  await ok('portal: a player cannot make his game official', assertFails(setDoc(doc(B, 'pc_games/bobs-game'), { owner: 'B', team: { B: 'owner' }, status: 'draft', official: true })));
  await ok('portal: an orders member does not edit store pages', assertFails(updateDoc(doc(E, 'pc_games/blockfall'), { sub: 'x' })));
  await ok('portal: the official price is the one in the database', assertSucceeds(setDoc(doc(C, 'users/C/library/blockfall__std'), { game: 'blockfall', edition: 'std', price: 29.99, status: 'pending', at: serverTimestamp() })));
  await ok('portal: not the old price', assertFails(setDoc(doc(B, 'users/B/library/blockfall__std'), { game: 'blockfall', edition: 'std', price: 39.99, status: 'pending', at: serverTimestamp() })));
  await ok('portal: a team of a developer game cannot make it official', assertFails(updateDoc(doc(A, 'pc_games/my-game'), { official: true })));
  await ok('portal: an orders member confirms a payment', assertSucceeds(updateDoc(doc(E, 'users/C/library/blockfall__std'), { status: 'paid', paidAt: serverTimestamp() })));
  await ok('portal: a store editor does not', assertFails(updateDoc(doc(D, 'users/C/library/blockfall__std'), { status: 'granted', paidAt: serverTimestamp() })));
  await ok('portal: an orders member reads every library', assertSucceeds(getDocs(query(collectionGroup(E, 'library'), where('status', '==', 'pending')))));
  await ok('portal: a store editor does not read the players', assertFails(getDoc(doc(D, 'users/A'))));
  await ok('portal: a member writes his line in the log', assertSucceeds(setDoc(doc(D, 'audit/a1'), { by: 'D', byName: 'dana', at: serverTimestamp(), action: 'game.save', target: 'blockfall', detail: 'prices' })));
  await ok('portal: not in someone else\'s name', assertFails(setDoc(doc(D, 'audit/a2'), { by: 'E', byName: 'ed', at: serverTimestamp(), action: 'game.save', target: 'blockfall' })));
  await ok('portal: the log is never changed', assertFails(updateDoc(doc(D, 'audit/a1'), { detail: 'x' })));
  await ok('portal: the owner reads the log', assertSucceeds(getDoc(doc(ADM, 'audit/a1'))));
  await ok('portal: the owner removes a member', assertSucceeds(deleteDoc(doc(ADM, 'staff/D')))); }
await env.cleanup();
console.log(failed ? failed + ' FAILED' : 'ALL PASSED'); process.exit(failed ? 1 : 0);
