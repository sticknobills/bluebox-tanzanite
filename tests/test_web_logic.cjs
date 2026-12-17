// Run the exact generated HTML script with real SHA-256/Blob support and a
// minimal DOM harness. This validates patching logic, not browser rendering.
// Usage: node tests/test_web_logic.cjs [original BLUEBOX.BIN]; without the file, only the page checks run.
const fs=require('fs'),path=require('path'),vm=require('vm'),crypto=require('crypto');
const root=path.resolve(__dirname,'..'),stock=process.argv[2]?fs.readFileSync(process.argv[2]):null;
const manifest=JSON.parse(fs.readFileSync(path.join(root,'patch_manifest.json')));
const html=fs.readFileSync(path.join(root,'patch_bluebox.html'),'utf8'),script=html.match(/<script>([\s\S]*)<\/script>/)[1];
const elements=Object.fromEntries([...html.matchAll(/\bid="([^"]+)"/g)].map(x=>[x[1],{files:[],hidden:true,disabled:true,textContent:''}]));
const ctx={document:{getElementById:id=>elements[id]},crypto:crypto.webcrypto,Blob,URL,atob};ctx.globalThis=ctx;
vm.createContext(ctx);vm.runInContext(script,ctx);
let count=0;
function check(cond,msg){count++;if(!cond)throw Error(msg);console.log('PASS',msg);}
function select(buf){elements.file.files=[{name:'BLUEBOX.BIN',arrayBuffer:async()=>Uint8Array.from(buf).buffer}];elements.file.onchange();}
const refused=()=>elements.download.hidden&&elements.status.textContent.startsWith('ERROR:');
(async()=>{
check(html.includes('For bluebox desktop firmware 1.5.5 · v'+manifest.version)&&!html.includes('__VERSION__')&&!html.includes('__MANIFEST_JSON__'),'page shows the firmware and Tanzanite versions');
check(!/<(?:script|link|iframe)[^>]+(?:src|href)\s*=/i.test(html)&&!script.includes('fetch('),'page has no external resources or network calls');
check(!/restore|theme/i.test(html.replace(/const manifest=.*;\n/,''))&&!manifest.theme&&manifest.patches.every(p=>!('old' in p)),'no Restore, no themes, no original bytes');
check(html.includes('Keep a copy of the official BLUEBOX.BIN')&&html.includes('GNU GPL v3.0'),'page has the keep-a-copy warning and the licence');
check(elements.go.disabled&&!elements.file.disabled,'nothing to generate before a file is chosen');
if(stock){
 select(stock);const pending=elements.go.onclick();check(elements.go.disabled&&elements.file.disabled,'locked while generating');await pending;
 check(!elements.go.disabled&&!elements.download.hidden,'accepts the official file');
 const patched=Buffer.from(await (await fetch(elements.download.href)).arrayBuffer());
 check(crypto.createHash('sha256').update(patched).digest('hex')===manifest.patched_sha256,'output matches the expected checksum');
 select(patched);check(elements.download.hidden,'a new file clears the old download');await elements.go.onclick();check(refused(),'refuses an already patched file');
 select(Buffer.from('wrong firmware'));await elements.go.onclick();check(refused(),'refuses a wrong size');
 const bad=Buffer.from(stock);bad[0]^=1;select(bad);await elements.go.onclick();check(refused(),'refuses one changed byte');
}
console.log(count+' page checks passed. Browser rendering not exercised.');
})().catch(e=>{console.error(e);process.exitCode=1;});
