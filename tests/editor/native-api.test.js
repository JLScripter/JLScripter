const assert = require("assert");
const path = require("path");
const {pathToFileURL} = require("url");
const registry = require("../../vscode-extension/language/registry/library-registry");
const resolution = require("../../vscode-extension/language/model/resolution");
const {sourceDocument} = require("../../vscode-extension/language/model/source-index");
const {selectExecution} = require("../../vscode-extension/execution/execution-policy");
let version=0;
function document(text) {
  const filename=path.resolve("native-api.jls");
  const doc=sourceDocument(text,{fsPath:filename,toString:()=>pathToFileURL(filename).href},++version);
  doc.fileName=filename;return doc;
}
function members(text,receiver) {
  const doc=document(text);return resolution.member(doc,doc.positionAt(text.length),receiver)?.value?.children || {};
}
assert(registry.globals.includes("api"));
assert.equal(registry.roots.api.call.returnType,"ApiClient");
for(const name of ["get","post","put","patch","delete","req"])
  assert.equal(registry.roots.api.children[name].returnType,"ApiRequest");
assert.equal(registry.roots.api.children.server.returnType,"HttpServer");
assert.equal(registry.roots.api.children.post.parameters.length,3);
assert.equal(registry.roots.api.children.get.maxArgs,2);
assert.equal(registry.types.ApiClient.children.post.parameters.length,3);
assert(members('va c = api("http://127.0.0.1")\nc.',"c").get);
assert(members('va r = api.get("http://127.0.0.1")\nr.',"r").loading);
assert(members('fluxo func main(){\nva res = aguarda api.get("http://127.0.0.1")\nres.',"res").status);
assert(members('async func main(){\nlet res = await api("http://127.0.0.1").get()\nres.',"res").data);
assert(members('api.get("http://127.0.0.1").then(func(res){\nres.',"res").headers);
assert(members('api.get("http://127.0.0.1").pegar(func(e){\ne.',"e").message);
assert(members('async func load(){return await api.get("http://127.0.0.1")}\nasync func main(){\nlet res = await load()\nres.',"res").status);
assert(members('fluxo func load(){retorne aguarda api.get("http://127.0.0.1")}\nva pending = load()\npending.',"pending").then);
assert(members('fluxo func main(){tenta {va res=aguarda api.get("http://127.0.0.1")}pegar(e){\ne.',"e").message);
for(const word of ["fluxo","async","aguarda","await","tenta","pegar","fim","lanca","throw"])
  assert(registry.keywords[word],word);
(async()=>{
  assert.equal((await selectExecution(document('api.get("http://127.0.0.1")'))).mode,"output");
  assert.equal((await selectExecution(document('va app = api.server()\napp.listen()'))).mode,"terminal");
  console.log("Native API editor contracts, inference and execution policy PASS");
})().catch(error=>{console.error(error);process.exitCode=1;});
