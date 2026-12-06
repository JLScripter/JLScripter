#pragma once
// Trusted presentation code owned by the renderer. No JLS program text is
// evaluated as JavaScript; model values enter through escaped JSON and DOM APIs.
namespace UIWeb {
inline constexpr const char* runtimeScript=R"JS(
(()=>{'use strict';
let token='',generatedBody=true,nodes=new Map(),cssNode=document.createElement('style');
cssNode.setAttribute('nonce',document.currentScript.nonce);document.head.appendChild(cssNode);
const previewCSS=document.createElement('style'),grid=document.createElement('div'),safeArea=document.createElement('div');
document.head.appendChild(previewCSS);
for(const overlay of [grid,safeArea]){overlay.setAttribute('aria-hidden','true');document.documentElement.appendChild(overlay);}
const allowed=['click','input','change','submit','focus','blur','keydown','keyup','mouseenter','mouseleave'];
const host=n=>n.__jlsHost||n;
function install(n){if(n.__jlsInstalled)return;n.__jlsInstalled=true;for(const event of allowed)n.addEventListener(event,e=>{
 const model=n.__jlsModel;const syncValue=(event==='input'||event==='change')&&['INPUT','TEXTAREA','SELECT'].includes(n.tagName);
 if(!model||(!model.events.includes(event)&&!syncValue)||n.disabled||!n.isConnected)return;
 if(event==='submit')e.preventDefault();
 const val=n.tagName==='SELECT'&&n.multiple?Array.from(n.selectedOptions,o=>o.value):String(n.value??'');
 chrome.webview.postMessage({kind:'event',token,node:model.key,event,value:val,checked:!!n.checked,key:String(e.key??''),keyCode:Number(e.keyCode??0)});
 });}
function sync(model,parent,next){
 let n=nodes.get(model.key);
 if(!n||n.tagName.toLowerCase()!==model.tag||!!n.__jlsHost!==!!model.choice){
  n=model.tag==='body'?document.body:document.createElement(model.tag);install(n);
  if(model.choice){const label=document.createElement('label');label.style.cssText='display:inline-flex;align-items:center;gap:6px';label.appendChild(n);n.__jlsHost=label;n.__jlsLabel=document.createTextNode('');label.appendChild(n.__jlsLabel);}
 }
 const previous=n.__jlsModel;
 n.__jlsModel=model;n.dataset.jlsNode=model.key;n.dataset.jlsTag=model.type;next.set(model.key,n);
 for(const name of Object.keys(previous?.attrs||{}))if(!(name in model.attrs)){
  n.removeAttribute(name);if(['value','checked','selected','disabled','multiple','readOnly'].includes(name))n[name]=name==='value'?'':false;
 }
 for(const [name,value] of Object.entries(model.attrs)){
  if(JSON.stringify(previous?.attrs[name])===JSON.stringify(value))continue;
  if(typeof value==='boolean'){n.toggleAttribute(name,value);if(name in n)n[name]=value;}
  else if(name==='value'&&'value' in n){if(n.value!==String(value))n.value=String(value);}
  else n.setAttribute(name,String(value));
 }
 if(!previous||previous.style!==model.style)n.style.cssText=model.style;
 if(model.choice)n.__jlsLabel.textContent=model.text;
 else if(model.tag==='textarea'){if(!previous||previous.text!==model.text)n.value=model.attrs.value??model.text;}
 else if(model.tag!=='input'){
  if(!n.__jlsText)n.__jlsText=document.createTextNode('');
  n.__jlsText.textContent=model.text;
  if(n.firstChild!==n.__jlsText)n.insertBefore(n.__jlsText,n.firstChild);
 }
 const wanted=[];
 for(const child of model.children){const item=sync(child,n,next);wanted.push(host(item));}
 if(!model.choice&&model.tag!=='textarea'&&model.tag!=='input'){
  const textNode=n.__jlsText;let cursor=textNode?textNode.nextSibling:n.firstChild;
  for(const child of wanted){if(child!==cursor)n.insertBefore(child,cursor);cursor=child.nextSibling;}
  const keep=new Set(wanted);if(textNode)keep.add(textNode);
  for(const child of Array.from(n.childNodes))if(!keep.has(child))child.remove();
 }
 if(model.tag!=='body'&&host(n).parentNode!==parent)parent.appendChild(host(n));
 return n;
}
function validateCSS(css){
 const declarations=/(?:^|[;{])\s*([a-zA-Z-]+)\s*:\s*([^;{}]*)(?=;|\})/g;
 let match;while((match=declarations.exec(css))!==null){
  const value=match[2].replace(/\s*!important\s*$/,'').trim();
  if(!CSS.supports(match[1],value))throw new Error('UIStyleValueError: valor CSS nao suportado em '+match[1]);
 }
}
function validateTree(model){validateCSS(model.style);for(const child of model.children)validateTree(child);}
window.__jlsUpdate=function(payload){
 try{
  validateCSS(payload.css);validateTree(payload.tree);
  if(token&&token!==payload.token)nodes=new Map();token=payload.token;generatedBody=payload.generatedBody;cssNode.textContent=payload.css;
  const next=new Map();sync(payload.tree,document.documentElement,next);nodes=next;
  window.__jlsReport={ok:true};
 }catch(error){window.__jlsReport={ok:false,error:String(error.message).slice(0,512)};}
 return window.__jlsReport;
};
window.__jlsPreview=function(s){
 // Defaults have zero specificity. Explicit classes, body rules and inline
 // styles always win; preview must never turn an authored dark page white.
 const enabled=!generatedBody||s.automaticBody;
 previewCSS.textContent=':where(body){margin:'+(enabled&&s.defaultMargin?'8px':'0')+';background:'+(enabled&&s.defaultBackground?'white':'transparent')+';padding:'+(enabled?s.bodyPadding:0)+'px}';
 grid.style.cssText='position:fixed;inset:0;pointer-events:none;z-index:2147483646;background-image:linear-gradient(#8882 1px,transparent 1px),linear-gradient(90deg,#8882 1px,transparent 1px);background-size:16px 16px;display:'+(s.showGrid?'block':'none');
 safeArea.style.cssText='position:fixed;pointer-events:none;z-index:2147483646;border:1px dashed #14a06e;top:'+s.safeAreaTop+'px;right:'+s.safeAreaRight+'px;bottom:'+s.safeAreaBottom+'px;left:'+s.safeAreaLeft+'px;display:'+(s.showSafeArea?'block':'none');
};
document.addEventListener('submit',e=>e.preventDefault());
document.addEventListener('click',e=>{const anchor=e.target.closest?.('a');if(anchor){e.preventDefault();if(anchor.hash&&anchor.origin===location.origin)document.getElementById(anchor.hash.slice(1))?.scrollIntoView();}});
window.__jlsUpdate(INITIAL_DOCUMENT);
})()
)JS";
}
