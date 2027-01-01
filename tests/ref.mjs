// reference answer from yt-dlp's own solver (ejs): node ref.mjs player.js n
import fs from 'fs'; import {createRequire} from 'module';
const E=process.env.EJS||'/home/claude/ref/ejs/', D=process.env.EJSD||'/tmp/hv/env/lib/python3.13/site-packages/yt_dlp_ejs/yt/solver/';
const jsc=new Function('require', fs.readFileSync(D+'core.min.js','utf8')+';return jsc')(createRequire(E));
const f=jsc.default||jsc; const r=f({type:'player',player:fs.readFileSync(process.argv[2],'utf8'),requests:[{type:process.argv[3].startsWith('s:')?'sig':'n',challenges:[process.argv[3].replace(/^s:/,'')]}],output_preprocessed:!!process.argv[4]});
if(process.argv[4]) fs.writeFileSync(process.argv[4],r.preprocessed_player);
const a=r.responses[0]; console.log(a.type=='result'?Object.values(a.data)[0]:'REFERR '+String(a.error).slice(0,200));
