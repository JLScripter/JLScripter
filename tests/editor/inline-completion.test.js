const assert = require("node:assert/strict");
const Module = require("module");
const original = Module._load;
let calls = 0;
Module._load = function (name, ...args) {
  if (name === "./completion") return { provideCompletionItems() { calls++; return [
    { label: "mostrar", insertText: { value: 'mostrar(${1:"Olá"})$0' }, range: { start: { line: 0, character: 0 }, end: { line: 0, character: 3 } } },
  ]; } };
  return original.call(this, name, ...args);
};
const { create } = require("../../vscode-extension/language/providers/inline-completion");
Module._load = original;
const api = { InlineCompletionItem: class { constructor(insertText, range) { this.insertText=insertText;this.range=range; } } };
const doc = { languageId: "jls", getText:()=>"mos", lineAt:()=>({text:"mos"}) };
const pos = {line:0,character:3};
assert.deepEqual(create(api,()=>false).provideInlineCompletionItems(doc,pos,{},{}),[]);
assert.equal(calls,0);
const provider=create(api,()=>true);
assert.equal(provider.provideInlineCompletionItems(doc,pos,{},{} )[0].insertText,'mostrar("Olá")');
assert.deepEqual(provider.provideInlineCompletionItems(doc,pos,{}, {isCancellationRequested:true}),[]);
assert.deepEqual(provider.provideInlineCompletionItems({...doc,languageId:"javascript"},pos,{},{}),[]);
assert.deepEqual(provider.provideInlineCompletionItems({...doc,getText:()=>"x".repeat(128001)},pos,{},{}),[]);
assert.equal(calls,1);
console.log("PASS local inline suggestions: opt-in, cancellation, language and size boundaries");
