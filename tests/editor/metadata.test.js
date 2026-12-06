"use strict";

const assert = require("assert");
const fs = require("fs");
const path = require("path");
const {
  generate,
  tokenize,
  args,
  runtimeHeader,
} = require("../../vscode-extension/scripts/generate-library-metadata");
const registry = require("../../vscode-extension/language/registry/library-registry");
const generated = JSON.parse(
  fs.readFileSync(
    path.join(__dirname, "../../vscode-extension/generated/library-metadata.json"),
    "utf8",
  ),
);
assert.strictEqual(runtimeHeader(generate()), runtimeHeader(generated), "The native header and IntelliSense must use the same generator.");

assert.deepStrictEqual(
  generate(),
  generated,
  "Generated public interfaces must match the current source",
);
assert.deepStrictEqual(
  generate(),
  generated,
  "Generation must be deterministic and repeatable",
);
for (const typeName of ["List", "String"]) {
  for (const method of Object.values(generated.types[typeName].children)) {
    assert(method.documentation.includes("Posicoes comecam em 0"));
    assert(!/base 1|0 indica o primeiro/.test(method.documentation));
  }
}
assert.deepStrictEqual(registry.globals.slice().sort(), [
  "api",
  "arquivo",
  "file",
  "hr",
  "system",
  "tempo",
  "time",
]);
for (const name of ["assets", "icons", "jlswind", "motion", "vector"])
  assert(registry.imports.includes(name), "Missing Universal V3 module #" + name);
assert.strictEqual(registry.wasm.windowMembers.route.parameters[1].name, "id");
assert.strictEqual(registry.wasm.windowMembers.request.minArgs, 4);
assert(!registry.getType("UIWindow").children.request);
assert.strictEqual(registry.deprecatedModules.math.canonicalName,"calc");
assert(registry.getRoot("calc").children.info);
assert.strictEqual(registry.globalRoots.file,"arquivo");
assert.strictEqual(Object.keys(registry.getRoot("arquivo").children).length,93);
assert.strictEqual(registry.deprecatedModules.file.canonicalName,"fs");
assert(registry.imports.includes("fs"));
assert.strictEqual(new Set(registry.imports).size, registry.imports.length);
assert(!registry.imports.includes("time"));
assert(!registry.imports.includes("tempo"));
for (const name of registry.imports)
  assert(registry.getRoot(name), `Missing official module ${name}`);
assert.deepStrictEqual(
  registry.getRoot("compiler").children,
  registry.getRoot("compilador").children,
);
assert.deepStrictEqual(
  registry.getRoot("time").children,
  registry.getRoot("tempo").children,
);

const moduleSource = fs.readFileSync(
  path.join(__dirname, "../../src/runtime/modules/official_modules.cpp"),
  "utf8",
);
for (const match of moduleSource.matchAll(
  /\{\s*"([^".]+)"\s*,\s*\w+Module::criar/g,
))
  assert(registry.imports.includes(match[1]));
const keywordsSource = fs.readFileSync(
  path.join(__dirname, "../../src/frontend/lexer/keywords.cpp"),
  "utf8",
);
const expectedKeywords = [
  ...keywordsSource.matchAll(/\{\s*"([^"]+)"\s*,\s*TokenType::/g),
].map((m) => m[1]);
assert.deepStrictEqual(
  registry.keywordNames.slice().sort(),
  expectedKeywords.sort(),
);
assert.strictEqual(registry.keywords.return.token, "RETORNE");
assert.strictEqual(registry.keywords.as.token, "AS");
const builtinSource = fs.readFileSync(
  path.join(__dirname, "../../src/runtime/core/builtin.cpp"),
  "utf8",
);
const expectedBuiltins = [
  ...builtinSource.matchAll(/funcoes\["([^"]+)"\]\s*=/g),
].map((m) => m[1]);
assert.deepStrictEqual(
  registry.builtinNames.slice().sort(),
  [...new Set([...expectedBuiltins,...require("../fixtures/math-legacy-surface.json").filter(name=>!["PI","E"].includes(name)),"dividir","divide","resto","remainder","potencia","pow","inteiroAleatorio","randomInteger","decimalAleatorio","randomDecimal"])].sort(),
);
for (const name of [
  "promess",
  "then",
  "returne",
  "classe",
  "quebra",
  "tentar",
  "capturar",
  "require",
])
  assert(!registry.keywords[name] && !registry.builtins[name]);

assert(registry.getRoot("api").children.servidor);
assert(
  !registry.getRoot("api").children.adb &&
    !registry.getRoot("api").children.sqlite,
);
assert(registry.getRoot("connector").children.adb);
assert(!registry.getRoot("connector").children.servidor);
assert.strictEqual(
  registry.getRoot("database").children.sqlite.returnType,
  "DatabaseConnection",
);
assert.strictEqual(registry.getRoot("database").children.connect.returnType, "DatabaseConnection");
assert.strictEqual(registry.getRoot("database").children.conectar.returnType, "DatabaseConnection");
assert.strictEqual(
  registry.getRoot("api").children.servidor.returnType,
  "HttpServer",
);
assert.strictEqual(
  registry.getRoot("api").children.obter.returnType,
  "HttpResponse",
);
assert.strictEqual(
  registry.getRoot("mobile").children.connect.returnType,
  "AndroidDevice",
);
assert.strictEqual(
  registry.getRoot("file").children.readBytes.returnType,
  "ByteBuffer",
);
for (const retired of ["image"]) {
  assert(!registry.imports.includes(retired));
  assert(!registry.getRoot(retired));
}
assert(!registry.getType("ImageObject"), "Retired image type must remain absent");
assert(registry.imports.includes("audio"));
assert(registry.getType("WavAudio"), "Audio must expose WavAudio");
assert.strictEqual(registry.getRoot("audio").children.abrir.returnType, "WavAudio");
assert.strictEqual(
  registry.getRoot("ui").children.window.returnType,
  "UIWindow",
);
assert(
  registry.getType("DatabaseConnection").children.query &&
    registry.getType("DatabaseConnection").children.executar,
);
assert(
  registry.getType("Connection").children.state &&
    registry.getType("Connection").children.estado,
);
assert(
  registry.getType("AndroidDevice").children.brand &&
    registry.getType("AndroidDevice").children.marca,
);
assert(
  registry.getType("HttpServer").children.get &&
    registry.getType("HttpServer").children.listen,
);
assert(
  registry.getType("RequestObject").children.bytes &&
    registry.getType("ResponseObject").children.sendBytes,
);
assert(registry.getType("WhatsAppClient").children.message.children.sendImage);
assert.strictEqual(
  registry.getRoot("whatsapp").children.link.returnType,
  "string",
);
assert.strictEqual(
  registry.getRoot("whatsapp").children.open.returnType,
  "string",
);
assert.deepStrictEqual(
  registry.getRoot("whatsapp").children.link.parameters[0].aliases,
  ["telefone", "numero"],
);
assert.strictEqual(
  registry.getType("WhatsAppClient").children.media.children.upload
    .acceptsNamed,
  true,
);
assert.deepStrictEqual(
  registry
    .getType("WhatsAppClient")
    .children.message.children.sendAudio.parameters.map((p) => p.name),
  ["recipient", "source"],
);
assert.deepStrictEqual(
  registry
    .getType("WhatsAppClient")
    .children.message.children.sendDocument.parameters.map((p) => p.name),
  ["recipient", "source", "filename"],
);
assert.deepStrictEqual(
  registry.getType("HttpServer").children.get.parameters[1].callbackParameters,
  ["RequestObject", "ResponseObject"],
);
assert.strictEqual(
  registry.getRoot("connector").children.adb.parameters[2].optional,
  true,
);
assert.strictEqual(
  registry.getRoot("api").children.servidor.parameters[0].optional,
  true,
);
assert.strictEqual(registry.builtins.chat.parameters[0].optional, true);
assert.strictEqual(registry.getRoot("api").children.createServer.returnType, "HttpServer");
assert.strictEqual(registry.getRoot("api").children.createServer.aliasOf, "servidor");
assert.strictEqual(registry.getType("HttpServer").children.listen.maxArgs, 2);
assert.strictEqual(registry.getType("HttpServer").children.openBrowser.returnType, "string");
assert.strictEqual(registry.builtins.chat.maxArgs, 1);
assert.strictEqual(registry.builtins.chat.returnType, "string");
assert.strictEqual(registry.getRoot("hr").kind, "constant");
assert.strictEqual(registry.getRoot("time").children.now.maxArgs, 1);
assert.strictEqual(registry.getRoot("time").children.now.returnType, "object|number");
assert.strictEqual(registry.getRoot("whatsapp").children.chat.returnType, "string");
assert.strictEqual(
  registry.getType("DatabaseConnection").children.query.parameters[1].optional,
  true,
);

const cpp = tokenize(
  'module->definirNativo("x", [](const auto &a) { return Value::fromString(a[0].toString()); });',
);
const open = cpp.tokens.findIndex((t) => t.value === "definirNativo") + 1;
assert.strictEqual(
  args(cpp, open).length,
  2,
  "C++ toString identifiers must not be delimiter map prototype entries",
);
assert(Object.isFrozen(registry.roots));
assert(Object.isFrozen(registry.getRoot("api").children));
assert.deepStrictEqual(registry.provenance.warnings, []);
for (const type of Object.values(generated.types)) {
  for (const [name, member] of Object.entries(type.children || {})) {
    if (!member.source?.file.startsWith("src/runtime/interpreter/")) continue;
    const sourceLines = fs
      .readFileSync(path.join(__dirname, "../..", member.source.file), "utf8")
      .split(/\r?\n/);
    assert(
      sourceLines[member.source.line - 1]?.includes(`"${name}"`),
      `Invalid interpreter provenance for ${name}`,
    );
  }
}
const payload = JSON.stringify(generated);
assert(
  !payload.includes("#include") && !payload.includes("std::make_shared"),
  "Only public interface metadata is shipped",
);
assert(!payload.includes("D:\\JLScripter") && !payload.includes("C:\\Users"));
assert(Object.keys(generated.ui.elements).length > 100);
assert.strictEqual(generated.ui.aliases.btn, "button");
assert.deepStrictEqual(generated.ui.selectors, ["element", "class", "id"]);
assert.strictEqual(generated.ui.elements.img.voidElement, true);
assert.strictEqual(generated.ui.elements.img.renderer, "Image");
assert.strictEqual(generated.ui.elements.audio.nativeSupported, false);
assert.strictEqual(generated.ui.elements.canvas.nativeSupported, false);
assert.strictEqual(generated.ui.elements.switch.renderer, "Choice");
console.log(
  `metadata: ${registry.imports.length} real official imports, ${registry.keywordNames.length} lexer keywords, ${registry.builtinNames.length} runtime builtins, ${Object.keys(registry.types).length} returned/native object interfaces`,
);

const collectionContracts = fs.readFileSync(path.join(__dirname, "../../src/runtime/collections/collection_methods.def"), "utf8");
let collectionCount = 0;
for (const match of collectionContracts.matchAll(/JLS_METHOD\((LISTA|OBJECT), \w+, "(\w+)", "(\w+)", (\d+), (\d+)/g)) {
  const [, type, pt, en, min, max] = match;
  const nodes = generated.types[type === "LISTA" ? "List" : "Object"].children;
  for (const name of [pt, en]) {
    assert(nodes[name], name);
    assert.equal(nodes[name].minArgs, +min);
    assert.equal(nodes[name].maxArgs, +max);
    assert(nodes[name].documentation);
  }
  collectionCount++;
}
assert.equal(collectionCount, 97);

const stringContracts = fs.readFileSync(path.join(__dirname, "../../src/runtime/text/string_methods.def"), "utf8");
let stringContractCount = 0;
const publicStringNames = new Set();
for (const match of stringContracts.matchAll(/JLS_METHOD\(STRING, \w+, "(\w+)", "(\w+)", (\d+), (\d+)/g)) {
  const [, pt, en, min, max] = match;
  for (const name of new Set([pt, en])) {
    const node = generated.types.String.children[name];
    assert(node, name);
    assert.equal(node.minArgs, +min); assert.equal(node.maxArgs, +max);
    assert.equal(node.mutates, false); assert(node.documentation);
    publicStringNames.add(name);
  }
  stringContractCount++;
}
assert.equal(stringContractCount, 55);
assert.equal(publicStringNames.size, 109);
assert.equal(generated.types.String.children.split.returnElementType, "string");
assert.equal(generated.types.String.children.bytes.returnElementType, "number");
assert.equal(generated.types.String.children.format.variadic, true);

for (const name of ['cliente','client','normalizarNumero','numeroValido','mostrarQr']) assert(generated.roots.whatsapp.children[name],name);
assert.equal(generated.roots.whatsapp.children.cliente.returnType,'WhatsAppLocalClient');
assert.equal(generated.types.WhatsAppLocalClient.children.mensagem.parameters[0].callbackParameters[0],'WhatsAppMessage');
assert.equal(generated.types[generated.types.WhatsAppLocalClient.children.enviarMensagem.returnType].awaitType,'WhatsAppMessage');
assert(generated.types.WhatsAppMessage.children.responder);
assert(generated.types.WhatsAppContact.children.bloquear);
assert(generated.types.WhatsAppGroup.children.promover);
for(const name of ['criarPasta','removerPasta','listar','glob','observar','temporario','pastaTemporaria'])assert(generated.roots.fs.children[name],name);
assert.equal(generated.roots.fs.children.listar.minArgs,1);
assert.equal(generated.roots.fs.children.listar.maxArgs,2);
assert.equal(generated.roots.fs.children.observar.returnType,'FileWatcher');
assert.equal(generated.roots.json.children.definir.maxArgs,3);
assert.equal(generated.roots.json.children.obter.maxArgs,2);
assert.equal(generated.roots.json.children.get.aliasOf,'obter');
assert.equal(generated.roots.json.children.set.aliasOf,'definir');
for(const name of ['perguntar','selecionar','tabela','loading','progresso'])assert(generated.roots.cli.children[name],name);
assert.equal(generated.types.CliApp.children.comando.returnType,'CliCommandDefinition');
assert.deepEqual(generated.types.CliCommandDefinition.children.executar.parameters[0].callbackParameters,['CliContext']);
console.log('official contracts: runtime-sourced FS, JSON, CLI, WhatsApp, awaitable types and callback context PASS');

for(const name of ["adicionar","append","removerEm","removeAt","substituirEm","splice","concatenar","concat"])assert(generated.types.List.children[name].variadic,name);
assert(generated.types.Object.children.remover.variadic);
for(const [name,target] of [["removerUltimo","retirar"],["removerPrimeiro","retirarInicio"],["at","pegar"],["includes","contem"]])assert.equal(generated.types.List.children[name].aliasOf,target);
for(const m of fs.readFileSync(path.join(__dirname,"../../src/std/calc/calc_functions.def"),"utf8").matchAll(/JLS_CALC\((\w+),\s*\w+,\s*"([^"]+)",\s*"([^"]+)",\s*(\d+),\s*(\d+)/g)){
 const owners={root:generated.roots.calc,stats:generated.roots.calc.children.estatistica,probability:generated.roots.calc.children.probabilidade,units:generated.roots.calc.children.unidades,finance:generated.roots.calc.children.financeiro,linear:generated.roots.calc.children.algebraLinear,optimization:generated.roots.calc.children.otimizar};
 for(const name of [m[2],m[3]]) {const node=owners[m[1]].children[name];assert(node,name);assert.equal(node.minArgs,+m[4]);assert.equal(node.maxArgs,+m[5]);for(const key of ['category','mathematicalDomain','precision','limitations','version','example','errors'])assert(node[key],name+': '+key);}
}
assert(!generated.builtins.avaliar,"Calc avancado nao pertence aos builtins do Core");
console.log("Collections V2 + Calc: real registration tables, variadic contracts, aliases and namespace isolation PASS");
