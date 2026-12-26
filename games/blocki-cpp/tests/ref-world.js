// runs the original worker (reference/world-worker.js) and writes every generated chunk to a binary file for tests/world_test.cpp
// usage: node ref-world.js world-worker.js out.bin
const fs=require('fs'), path=require('path');
const src=fs.readFileSync(process.argv[2],'utf8'); const D=path.join(__dirname,'..','data');
const MATS=JSON.parse(fs.readFileSync(path.join(D,'mats.json'),'utf8')), TAVG=JSON.parse(fs.readFileSync(path.join(D,'tavg.json'),'utf8'));
const ORES=[[118,0,20,17,-63,129,1,0],[62,0,12,9,-87,9,1,0],[193,194,16,10,-79,49,1,0],[191,192,4,9,-127,-31,1,0],[197,198,4,8,-127,-48,0,0],[195,196,2,7,-95,-31,1,0],[87,0,7,4,-143,-47,1,0],[199,200,20,3,-79,417,1,1]];
const CASES=require(path.join(__dirname,'world-cases.json'));
let reply=null; globalThis.self=globalThis; globalThis.postMessage=m=>{ reply=m; };
require('vm').runInThisContext(src);
self.onmessage({data:{type:'init',mats:MATS,tavg:TAVG}}); self.onmessage({data:{type:'ebits',ebits:new Uint8Array(8192*4096/8)}});
const out=[]; const u32=v=>{ const b=Buffer.alloc(4); b.writeUInt32LE(v>>>0); out.push(b); }; const arr=a=>{ u32(a?a.length:0); if(a&&a.length) out.push(Buffer.from(a.buffer,a.byteOffset,a.byteLength)); };
u32(CASES.length);
for(const cs of CASES){ const genv=isNaN(+cs.genv)?cs.genv:+cs.genv;
  const cfg={seed:cs.seed,GENV:genv,ORES:cs.ores?ORES:null,SPX:cs.spx,SPZ:cs.spz,WSZ:cs.wsz,GOX:cs.gox||0,GOZ:cs.goz||0,BIOV:cs.biov,BSCALE:cs.bscale||1};
  u32(cs.chunks.length);
  for(const [cx,cz] of cs.chunks){ reply=null; self.onmessage({data:{type:'gen',id:1,cx,cz,cfg}}); if(reply.type!=='gen') throw new Error(reply.msg);
    u32(cx); u32(cz); arr(reply.rec); arr(reply.gc); arr(reply.ctop); arr(reply.cav); arr(reply.g); arr(reply.sol); }
}
fs.writeFileSync(process.argv[3],Buffer.concat(out));
