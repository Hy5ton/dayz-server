// Uncompressed DayZ PBO. Signing is handled separately by DayZ Tools.
const fs=require('fs'),path=require('path'),crypto=require('crypto');
const base=path.join(__dirname,'src','PDRSTeam');
const str=s=>Buffer.from(s+'\0');
const parts=[Buffer.from([0,115,114,101,86]),Buffer.alloc(16),str('product'),str('dayz'),str('prefix'),str('PDRSTeam'),str('')],body=[];
function add(dir){
 for(const f of fs.readdirSync(dir,{withFileTypes:true})){
  const file=path.join(dir,f.name);
  if(f.isDirectory()){add(file);continue}
  if(!/\.(cpp|c|layout)$/.test(f.name))continue;
  const bytes=fs.readFileSync(file),h=Buffer.alloc(20);
  h.writeUInt32LE(bytes.length,16);
  parts.push(str(path.relative(base,file).replaceAll('/','\\')),h);body.push(bytes);
 }
}
add(base);
const pbo=Buffer.concat([...parts,Buffer.alloc(21),...body]);
fs.writeFileSync(path.join(__dirname,'@PDRS-team','Addons','PDRS-team.pbo'),Buffer.concat([pbo,Buffer.alloc(1),crypto.createHash('sha1').update(pbo).digest()]));
console.log(body.length,'files',pbo.length,'bytes');
