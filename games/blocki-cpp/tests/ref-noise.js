// reference numbers from the original's own functions (games/blocki-cpp/reference/world-worker.js)
const fs=require('fs'); let src=fs.readFileSync(process.argv[2],'utf8'); src=src.slice(0, src.lastIndexOf('(function wkMain')); src=src.replace('function earthMask(){ return EBITS; }','');
const f=new Function(src+'\nreturn {h2,vn,fbm,mulberry,hashf,h3,vn3,nz,smooth};')(); const out=[];
for(let i=0;i<200;i++){ const x=(i*7.31-300.2), y=(i*3.17+11.9), s=(i*13)|0; out.push(f.h2(i*37-500,i*11,s), f.vn(x,y,s), f.fbm(x*.013,y*.02,s), f.hashf(x,y,i), f.h3(i,-i*3,i*5,s), f.vn3(x*.1,y*.1,x*.05,s), f.nz(x,y,.0019,s)); }
const r=f.mulberry(4242); for(let i=0;i<50;i++) out.push(r());
fs.writeFileSync(process.argv[3], out.map(v=>v.toPrecision(17)).join('\n'));
