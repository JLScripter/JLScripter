// Executes real WASM and production JS bridge using a minimal browser API test double.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const path = require('node:path');
const dist = process.argv[2];
if (!dist) throw new Error('usage: node wasm_ui_host_test.cjs dist');
const wait = () => new Promise(resolve => setTimeout(resolve, 30));
class Element {
    constructor(tag) { this.tagName=tag; this.children=[]; this.attributes={}; this.handlers={}; this.textContent=''; this.hidden=false; if(['input','button','textarea','select'].includes(tag)) this.value=''; }
    append(node) { this.children.push(node); }
    contains(node) { return node===this || this.children.some(child=>child.contains(node)); }
    replaceChildren() { this.children=[]; }
    setAttribute(name,value) { this.attributes[name]=value; if(name==='id'||name==='type'||name==='value')this[name]=value; }
    toggleAttribute(name,value) { this[name]=value; }
    addEventListener(name,fn) { this.handlers[name]=fn; }
    click() { this.handlers.click({type:'click',target:this,preventDefault(){}}); }
}
const persistence=new Map();
async function boot() {
    const root=new Element('jls-app');root.id='jls-root';const output=new Element('pre');output.id='jls-output';
    function find(n,id){ if(n.id===id)return n;for(const c of n.children){const match=find(c,id);if(match)return match;}return null; }
    const document={getElementById:id=>find(root,id)||find(output,id),createElement:tag=>new Element(tag)};
    let hash=''; const location={href:'http://localhost:8080/',origin:'http://localhost:8080',get hash(){return hash;},set hash(v){hash=v.startsWith('#')?v:'#'+v;}};
    const errors=[];
    const globals={document,location,HTMLElement:Element,TextDecoder,URL,WebAssembly,Uint8Array,AbortController,setTimeout,clearTimeout,
        window:{addEventListener(){}},localStorage:{setItem:(k,v)=>persistence.set(k,v),getItem:k=>persistence.get(k)||null},
        console:{error:e=>errors.push(String(e))},fetch:async url=>{const file=new URL(url,location.href).pathname.slice(1);return new Response(fs.readFileSync(path.join(dist,file)));}};
    vm.runInNewContext(fs.readFileSync(path.join(dist,'loader.js'),'utf8'),globals);await wait();
    return {root,output,errors,$:id=>document.getElementById(id),document};
}
(async()=>{
    let p=await boot();assert.equal(p.$('contador').textContent,'0',p.output.textContent);assert.equal(p.root.children[0].tagName,'header');
    p.$('mais').click();p.$('mais').click();assert.equal(p.$('contador').textContent,'2');
    p.$('nome').value='Lucas';p.$('saudar').click();assert.equal(p.$('saudacao').textContent,'Ola, Lucas');assert.deepEqual(p.errors,[]);
    p=await boot();assert.equal(p.$('contador').textContent,'2');p.$('sobre').click();assert.equal(p.$('pagina-inicio').hidden,true);assert.equal(p.$('pagina-sobre').hidden,false);
    p.$('consultar').click();await wait();assert.equal(p.$('resposta').textContent,'JLScript');p.$('inicio').click();p.$('menos').click();assert.equal(p.$('contador').textContent,'1');p.$('reset').click();assert.equal(p.$('contador').textContent,'0');assert.deepEqual(p.errors,[]);
    console.log('PASS: actual WASM, imported UI fragment, callbacks, state, form, storage, routes and JSON fetch (host test double)');
})().catch(e=>{console.error(e);process.exitCode=1;});
