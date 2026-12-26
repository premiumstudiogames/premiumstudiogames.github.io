// runs the original's mesh jobs ('mesh' and 'cmesh') on generated chunks + every block shape, writes inputs and outputs for tests/mesh_test.cpp
const fs=require('fs'), path=require('path'); const D=path.join(__dirname,'..','data');
const src=fs.readFileSync(process.argv[2],'utf8');
const MATS=JSON.parse(fs.readFileSync(path.join(D,'mats.json'),'utf8')), TAVG=JSON.parse(fs.readFileSync(path.join(D,'tavg.json'),'utf8')), ORES=JSON.parse(fs.readFileSync(path.join(D,'ores.json'),'utf8'));
let reply=null; globalThis.self=globalThis; globalThis.postMessage=m=>{ reply=m; }; require('vm').runInThisContext(src);
self.onmessage({data:{type:'init',mats:MATS.map(m=>m?{t:m.t,k:m.k,tr:m.tr,own:m.own}:null),tavg:TAVG}});
const out=[]; const u32=v=>{ const b=Buffer.alloc(4); b.writeInt32LE(v|0); out.push(b); }; const arr=a=>{ u32(a?a.length:0); if(a&&a.length) out.push(Buffer.from(a.buffer,a.byteOffset,a.byteLength)); };
const CASES=[[5,3,1,31,31],[5,3,1,30,31],[2,0,1,31,31],[5,2,7,20,25],[5,0,1,40,12],[5,3,42,28,33]];
u32(CASES.length);
let rs=12345; const rnd=()=>{ rs=(Math.imul(rs,1103515245)+12345)|0; return ((rs>>>8)&0xffff)/65536; };
for(const [G,BV,sd,cx,cz] of CASES){ const cfg={seed:sd,GENV:G,ORES,SPX:500,SPZ:500,WSZ:1000,GOX:0,GOZ:0,BIOV:BV,BSCALE:1};
  self.onmessage({data:{type:'gen',id:1,cx,cz,cfg}}); const d=reply; const x0=cx*80, z0=cz*80; const L=[];
  for(let i=0;i<d.rec.length;i+=8){ const m=d.rec[i+4]; L.push(d.rec[i],d.rec[i+1],d.rec[i+2],d.rec[i+3],d.rec[i+6],m,MATS[m].k,0,d.rec[i+7],1); }
  // every shape, rotation and tilt, and plants, up in the air
  let n=0; for(const sh of [1,2,3,4,5,6,7,8,20,21]) for(let r=0;r<12;r++){ const s=[1,2,4,5][n%4]; L.push(x0+(n%13)*6,80+(n%3)*6,z0+((n/13)|0)*6,s,s,[8,3,5,180][n%4],0,sh,r,1); n++; }
  for(let i=0;i<10;i++) L.push(x0+2+i*7,92,z0+70,[1,2,3][i%3],1,[15,16,18,29,30][i%5],1,0,0,1);
  const rec=new Float32Array(L); const W=86, own=d.sol.slice(), bord=new Uint8Array((W*W-6400)*100+W*W*2); for(let i=0;i<bord.length;i++) bord[i]=rnd()<.5?1:0;
  arr(new Int32Array([G==='flat'?-1:G,BV,sd,cx,cz])); arr(new Int32Array(Array.from(rec))); arr(own); arr(bord);
  reply=null; self.onmessage({data:{type:'mesh',id:2,rec,own:own.slice(),bord:bord.slice(),x0,z0,cfg}}); if(reply.type!=='mesh') throw new Error(reply.msg); const A=reply.A;
  for(const k of ['pos','nor','col','bu','tl','ao']) arr(A[k]); arr(new Uint32Array(Array.from(A.ind))); arr(new Int32Array(A.ranges.flat()));
  const W2=18, sol=new Uint8Array(W2*W2*400); for(let i=0;i<sol.length;i++) sol[i]=rnd()<.6?1:0;
  for(let Y=0;Y<400;Y++)for(let Z=0;Z<16;Z++)for(let X=0;X<16;X++) sol[(X+1)+W2*((Z+1)+W2*Y)]=d.gc[X+16*(Z+16*Y)]?1:0;
  arr(sol); arr(d.gc); arr(d.ctop);
  reply=null; self.onmessage({data:{type:'cmesh',id:3,sol:sol.slice(),gc:d.gc.slice(),top:d.ctop.slice(),x0,z0,cfg}}); if(reply.type!=='cmesh') throw new Error(reply.msg);
  for(const P of ['U','L']){ const R=reply.R[P]; u32(R?1:0); if(R){ for(const k of ['pos','nor','col','bu','tl','ao','dk']) arr(R[k]); arr(new Uint32Array(Array.from(R.ind))); arr(new Int32Array(R.ranges.flat())); } }
}
fs.writeFileSync(process.argv[3],Buffer.concat(out));
