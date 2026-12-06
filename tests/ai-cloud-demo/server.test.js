const {test,after} = require('node:test');
const assert = require('node:assert/strict');
const {server,normalizeError} = require('../../test_site/server.js');
let base;
async function start(){if(server.listening)return;await new Promise(r=>server.listen(0,'127.0.0.1',r));base=`http://127.0.0.1:${server.address().port}`;}
after(()=>server.close());
test('servidor: health retorna JSON',async()=>{await start();const r=await fetch(base+'/api/health');assert.equal(r.status,200);assert.equal((await r.json()).ok,true);});
test('servidor: entrega HTML',async()=>{await start();const r=await fetch(base+'/');assert.equal(r.status,200);assert.match(await r.text(),/JLS AI/);});
test('servidor: bloqueia metodo errado na API',async()=>{await start();const r=await fetch(base+'/api/chat');assert.equal(r.status,404);});
test('servidor: exige chave',async()=>{await start();const r=await fetch(base+'/api/chat',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({model:'gemma4:31b',messages:[{role:'user',content:'oi'}]})});assert.equal(r.status,400);assert.match((await r.json()).error,/API Key/);});
test('erros: 429 informa limite',()=>assert.match(normalizeError(429),/Limite/));

test('API HTTP: AI Horde retorna modelos de texto sem exigir chave',async()=>{
 await start();const original=global.fetch;
 global.fetch=async(url,options)=>{
   if(String(url).includes('aihorde.net/api/v2/status/models'))return {ok:true,status:200,json:async()=>[{name:'codigo-ia',count:2},{name:'offline',count:0}]};
   return original(url,options);
 };
 try{
   const response=await original(base+'/api/models?provider=horde');
   assert.equal(response.status,200);
   const data=await response.json();
   assert.deepEqual(data.models,['codigo-ia']);
 }finally{global.fetch=original;}
});

test('API HTTP: AI Horde recebe resposta do worker após fila',async()=>{
 await start();const original=global.fetch;let polls=0;
 global.fetch=async(url,options)=>{
   if(String(url).endsWith('/generate/text/async'))return {ok:true,status:202,json:async()=>({id:'queue-job'})};
   if(String(url).endsWith('/generate/text/status/queue-job')){polls++;return {ok:true,status:200,json:async()=>({done:true,generations:[{text:'Olá do worker remoto'}]})};}
   return original(url,options);
 };
 try{
  const response=await original(base+'/api/chat',{method:'POST',headers:{'Content-Type':'application/json','X-AI-Key':'chave-simulada'},body:JSON.stringify({provider:'horde',model:'codigo-ia',messages:[{role:'user',content:'Oi'}]})});
  assert.equal(response.status,200);
  const raw=await response.text();
  assert.match(raw,/Olá do worker remoto/);
  assert.match(raw,/"done":true/);
  assert.equal(polls,1);
 }finally{global.fetch=original;}
});
