import { chromium } from 'playwright';
import assert from 'node:assert/strict';
import { createServer } from 'node:http';
import { mkdir, readFile } from 'node:fs/promises';
import { once } from 'node:events';
const server=createServer(async(req,res)=>{
 const name={'/':'trumbo-gpu.html','/trumbo-gpu.js':'trumbo-gpu.js'}[req.url];
 if(!name){res.writeHead(404).end();return;}
 try{const data=await readFile(new URL('../public/'+name,import.meta.url));res.writeHead(200,{'Content-Type':name.endsWith('.html')?'text/html':'text/javascript'});res.end(data)}catch{res.writeHead(500).end()}
});
let browser;
try{
 await mkdir('gpu-evidence',{recursive:true});server.listen(0,'127.0.0.1');await once(server,'listening');
 browser=await chromium.launch({headless:true,args:['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
 const page=await browser.newPage({viewport:{width:800,height:900},reducedMotion:'reduce'});
 const errors=[];page.on('pageerror',e=>errors.push(e.message));
 await page.goto('http://127.0.0.1:'+server.address().port);
 const canvas=page.locator('#view');await page.waitForFunction(()=>document.querySelector('#status').textContent.includes('p50'),{},{timeout:15000});
 const sample=async()=>page.evaluate(()=>new Promise(resolve=>requestAnimationFrame(()=>{const c=document.querySelector('#view');const g=c.getContext('webgl2');const data=new Uint8Array(c.width*c.height*4);g.readPixels(0,0,c.width,c.height,g.RGBA,g.UNSIGNED_BYTE,data);let colored=0;for(let i=0;i<data.length;i+=4)if(data[i+1]>data[i]+12&&data[i+2]>data[i]+8)colored++;resolve({colored,bytes:Array.from(data.filter((_,i)=>i%64===0))})})));
 const neutral=await sample();assert.ok(neutral.colored>1000,'Expected visible teal character');
 await canvas.screenshot({path:'gpu-evidence/idle.png'});
 for(const [index,name] of [[1,'listening'],[2,'thinking'],[4,'sleepy'],[5,'wave']]){
  await page.locator('#pose').selectOption({index});await page.waitForTimeout(150);const next=await sample();
  assert.ok(next.colored>1000,name+' nonblank');assert.notDeepEqual(next.bytes,neutral.bytes,name+' differs from idle');await canvas.screenshot({path:'gpu-evidence/'+name+'.png'});
 }
 assert.deepEqual(errors,[]);console.log('GPU pilot: nonblank and distinct poses; software GPU in CI, not hardware benchmark');
}finally{await browser?.close();server.close()}
