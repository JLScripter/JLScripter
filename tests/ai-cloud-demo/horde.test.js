const {test}=require('node:test');
const assert=require('node:assert/strict');
const {getHordeModels,generateHorde,promptFromMessages}=require('../../test_site/horde');
const reply=(data,status=200)=>({ok:status>=200&&status<300,status,json:async()=>data});
const messages=[{role:'system',content:'Responda em pt-BR'}, {role:'user',content:'Oi'}];

test('AI Horde: modelos online obtidos do catálogo remoto',async()=>{
  const seen=[];
  const fetcher=async(url,opts)=>{seen.push(url);return reply([{name:'offline',count:0},{name:'modelo-a',count:2},{name:'modelo-b',count:4}]);};
  const models=await getHordeModels(fetcher);
  assert.deepEqual(models.map(m=>m.name),['modelo-b','modelo-a']);
  assert.match(seen[0],/status\/models\?type=text/);
});

test('AI Horde: cria trabalho, consulta fila e recebe texto real',async()=>{
  const calls=[];
  let polls=0;let progress=[];
  const fetcher=async(url,opts={})=>{
    calls.push({url,method:opts.method||'GET',headers:opts.headers,body:opts.body});
    if(url.endsWith('/generate/text/async'))return reply({id:'job-test'},202);
    if(url.endsWith('/generate/text/status/job-test')) {
      polls++;
      return reply(polls===1?{done:false,queue_position:3,wait_time:12}:{done:true,generations:[{text:'Resposta do modelo!'}]});
    }
    throw new Error('Rota desconhecida');
  };
  const result=await generateHorde({model:'modelo-a',messages,key:'chave-teste',temperature:.5,maxTokens:128,fetcher,wait:async()=>{},onStatus:status=>progress.push(status)});
  assert.equal(result,'Resposta do modelo!');
  assert.equal(polls,2);
  assert.equal(progress.at(-1).queue_position,3);
  assert.equal(calls[0].headers.apikey,'chave-teste');
  assert.equal(JSON.parse(calls[0].body).models[0],'modelo-a');
  assert.equal(calls.filter(c=>c.method==='DELETE').length,0);
});

test('AI Horde: cancelamento remove trabalho pendente',async()=>{
  const controller=new AbortController();let deleted=0;
  const fetcher=async(url,opts={})=>{
    if(opts.method==='POST')return reply({id:'job-cancel'},202);
    if(opts.method==='DELETE'){deleted++;return reply({});}
    throw new Error('Não devia consultar status');
  };
  await assert.rejects(generateHorde({model:'m',messages,key:'k',signal:controller.signal,fetcher,
    wait:async()=>{controller.abort();throw new Error('Cancelado');}}),/Cancelado/);
  assert.equal(deleted,1);
});

test('AI Horde: prompt inclui instruções e contexto',()=>{
  const prompt=promptFromMessages(messages);
  assert.match(prompt,/Instruções: Responda em pt-BR/);
  assert.match(prompt,/Usuário: Oi/);
  assert.match(prompt,/Assistente:$/);
});
