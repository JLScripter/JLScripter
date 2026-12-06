const assert = require("assert");
const path = require("path");
const { pathToFileURL } = require("url");
const parser = require("../../vscode-extension/language/model/parser");
const resolution = require("../../vscode-extension/language/model/resolution");
const { tokenize } = require("../../vscode-extension/language/model/tokenizer");
const {
  SourceIndex,
  sourceDocument,
} = require("../../vscode-extension/language/model/source-index");
const registry = require("../../vscode-extension/language/registry/api-tree");
let version = 0;
function uri(filename) {
  return { fsPath: filename, toString: () => pathToFileURL(filename).href };
}
function document(text, filename = path.resolve("model-test.jls")) {
  return sourceDocument(text, uri(filename), ++version);
}
const atEnd = (doc) => doc.positionAt(doc.getText().length);
function model(text) {
  return parser.analyze(document(text));
}
function members(text, chain) {
  const doc = document(text);
  return resolution.member(doc, atEnd(doc), chain)?.value.children || {};
}
function names(text) {
  const doc = document(text);
  return parser.visibleSymbols(doc, atEnd(doc)).map((s) => s.name);
}
assert(members('va data = tempo.agora()\ndata.', 'data').hora);
assert(!members('va data = tempo.agora()\ndata.', 'data').hour);
assert(members('va date = time.now()\ndate.', 'date').hour);
assert(!members('va date = time.now()\ndate.', 'date').hora);

// Tokens are source aligned, operators are complete, no fake exponent/hex syntax.
const source =
  'let n = 1.25\r\n// comentário\nlet s = "a\\\"b"\nif (n != 2 && n <= 3) { n++ }';
const tokens = tokenize(source);
for (const token of tokens)
  assert.equal(source.slice(token.offset, token.end), token.value);
for (const operator of ["!=", "&&", "<=", "++"])
  assert(tokens.some((t) => t.value === operator));
assert.equal(tokens.find((t) => t.kind === "string").literal, 'a"b');
const broken = model(
  "func erro(a] { va correto = 1 }\nfunc ok() { va local = 2 }",
);
assert(broken.diagnostics.some((d) => d.code === "JLS_DELIMITER"));
const openDoc = document("func parcial(valor) {\n va atual = 1\n");
assert(
  parser
    .visibleSymbols(openDoc, atEnd(openDoc))
    .some((s) => s.name === "valor"),
);

// Runtime lexical scopes are functions and catch, NOT arbitrary object/block braces.
assert(names("if (true) { va dentro = 1 }\nd").includes("dentro"));
assert(names("for (let i = 0; i < 1; i++) { va loop = 1 }\nl").includes("i"));
assert(
  !names("func primeira() { va privado = 1 }\nfunc segunda() {\n").includes(
    "privado",
  ),
);
assert(
  names("func outer(a) {\n func inner(b) {\n va soma = a + b\n").includes("a"),
);
assert(
  names("func outer(a) {\n func inner(b) {\n va soma = a + b\n").includes("b"),
);
assert(
  !names(
    "try { va compartilhado = 1 } catch (falha) { va local = 2 }\n",
  ).includes("falha"),
);
assert(
  !names(
    "try { va compartilhado = 1 } catch (falha) { va local = 2 }\n",
  ).includes("local"),
);
assert(names("try {} catch (falha) {\n").includes("falha"));
assert(
  names("try { va compartilhado = 1 } catch (falha) {}\n").includes(
    "compartilhado",
  ),
);

// Cross-category shadowing and declarations retain semantic identity.
const shadowDoc = document("import #api\nfunc outer(api) {\n api\n}\napi");
const inner = resolution.symbol(
  shadowDoc,
  shadowDoc.positionAt(shadowDoc.getText().indexOf(" api\n") + 4),
  "api",
);
assert(inner.parameter);
assert.equal(parser.resolveBinding(shadowDoc, atEnd(shadowDoc), "api"), "api");
assert.equal(
  parser.resolveBinding(
    shadowDoc,
    shadowDoc.positionAt(shadowDoc.getText().indexOf(" api\n") + 4),
    "api",
  ),
  null,
);
const siblingDoc = document(
  "func a() { va n = 1\nmostrar(n) }\nfunc b() { va n = 2\nmostrar(n) }",
);
const uses = parser
  .analyze(siblingDoc)
  .tokens.filter(
    (t) =>
      t.value === "n" && siblingDoc.getText().slice(t.end, t.end + 1) === ")",
  );
const ids = uses.map(
  (t) => resolution.symbol(siblingDoc, siblingDoc.positionAt(t.end), "n").id,
);
assert.notEqual(ids[0], ids[1]);
assert.deepEqual(
  Object.keys(members("import #api\nva api = 1\napi.", "api")),
  [],
);
assert(members("api.", "api").servidor);
assert(members("api.", "api").get);
assert(
  members("import [#api como app, #database como db]\napp.", "app").servidor,
);
assert(members("import #api como app\napi.", "api").servidor);

// Public native return types are real registry types, not every library at once.
const db = members(
  'import #database como db\nva banco = db.sqlite("app.db")\nbanco.',
  "banco",
);
assert(db.executar && db.query && db.fechar);
assert(!db.adb && !db.servidor);
const image = members(
  'import #image\nlet img = image.open("foto.png")\nimg.',
  "img",
);
assert.deepStrictEqual(Object.keys(image), []);
const bytes = members(
  'import #file\nva data = file.readBytes("foto.png")\ndata.',
  "data",
);
assert(bytes.toHex && bytes.toBase64);
assert(
  members(
    'import #database como db\ndb.sqlite("app.db").',
    'db.sqlite("app.db")',
  ).executar,
);
assert(
  members(
    'import #api\nlet app = api.server(3000)\napp.get("/", func(req, res) {\nreq.',
    "req",
  ).header,
);
assert(
  members(
    'import #api\nlet app = api.server(3000)\napp.get("/", func(req, res) {\nres.',
    "res",
  ).json,
);
assert(
  members(
    'let config = {title: "JLScript", nested: {active: true}}\nconfig.nested.',
    "config.nested",
  ).active,
);
assert(
  !members(
    'let config = {title: "JLScript", nested: {active: true}}\nconfig.',
    "config",
  ).active,
);
assert(
  members(
    "configuracao{porta: 3000, nested: {ok: true}}\nconfiguracao.",
    "configuracao",
  ).porta,
);
assert(
  members(
    'func make() { retorne {title: "real"} }\nva result = make()\nresult.',
    "result",
  ).title,
);
assert(
  members(
    'func make() { return {title: "real"} }\nlet result = make()\nresult.',
    "result",
  ).title,
);
assert(
  members("import [#file as files, #csv como tabela]\nfiles.", "files")
    .readBytes,
);
assert(
  members("import [#file as files, #csv como tabela]\ntabela.", "tabela").read,
);
assert(
  !model('func f() { return {title: "value"} }').variables.some(
    (v) => v.name === "return",
  ),
);
assert(names("va anonima = func(value, optional = 1) {\n").includes("value"));
assert(
  model("va anonima = func(value, optional = 1) {}\nanonima(")
    .variables.find((v) => v.name === "anonima")
    .parameters.includes("optional"),
);
assert(
  !members(
    "let desconhecido = funcaoInexistente()\ndesconhecido.",
    "desconhecido",
  ).sqlite,
);

// Strings/comments cannot introduce imports or declarations, including EOF.
assert(
  !model('"import #api"\n// import #database\n/* va falso = 1 */').imports
    .length,
);
for (const text of ["// api.", "/* api.", '"api.']) {
  const doc = document(text);
  assert.equal(parser.isCodeAt(doc, atEnd(doc)), false);
}
const closedString = document('"ok"');
assert(parser.isCodeAt(closedString, atEnd(closedString)));
const sameUri = uri(path.resolve("cache-model.jls"));
const before = sourceDocument("import #api\napi.", sameUri, 1);
const after = sourceDocument("import #connector\nconnector.", sameUri, 2);
assert(parser.analyze(before).imports.includes("api"));
assert.deepEqual(parser.analyze(after).imports, ["connector"]);

// A real .jls file is indexed on demand, relative imports share the source scope.
const fixture = path.resolve(__dirname, "fixtures/language-service");
const index = new SourceIndex({ roots: [fixture], uriFactory: uri });
parser.setSourceIndex(index);
const consumer = document(
  'import "./nested.jls"\nsomar(2)\nconta.\n',
  path.join(fixture, "consumer.jls"),
);
index.open(consumer);
const parsed = parser.analyze(consumer);
assert(parsed.sourceImports[0].target.fsPath.endsWith("nested.jls"));
const imported = resolution.symbol(
  consumer,
  consumer.positionAt(consumer.getText().indexOf("somar(2)") + 3),
  "somar",
);
assert(imported.imported);
assert(imported.uri.fsPath.endsWith("helpers.jls"));
assert.equal(imported.parameters.join(","), "a,b");
assert(members(consumer.getText(), "conta").executar === undefined); // Different filepath cannot accidentally use this index's imports.
assert(
  resolution.member(consumer, atEnd(consumer), "conta").value.children.executar,
);
assert(
  resolution.member(consumer, atEnd(consumer), "criarObjeto()").value.children
    .config,
);
assert(!resolution.symbol(consumer, consumer.positionAt(0), "somar"));
const badAlias = document(
  'import "./helpers.jls" como outro\noutro.',
  path.join(fixture, "bad.jls"),
);
assert(
  parser
    .analyze(badAlias)
    .importErrors.some((error) => /não aceita alias/.test(error.message)),
);
assert.equal(resolution.member(badAlias, atEnd(badAlias), "outro"), null);
const missing = document(
  'import "./missing.jls"',
  path.join(fixture, "missing-consumer.jls"),
);
assert(
  parser
    .analyze(missing)
    .diagnostics.some((d) => /não encontrado/.test(d.message)),
);
const circular = document(
  'import "./circular-a.jls"',
  path.join(fixture, "circular-consumer.jls"),
);
assert.doesNotThrow(() => parser.analyze(circular));

// Unsaved open-document changes invalidate consumers, even when VS Code mutates
// the same TextDocument instance in place rather than producing a new object.
const helperPath = path.join(fixture, "helpers.jls");
let helperText = "va atualizado = 42";
const mutable = {
  ...document(helperText, helperPath),
  getText: () => helperText,
};
index.open(mutable);
const live = document(
  'import "./helpers.jls"\natualizado',
  path.join(fixture, "live.jls"),
);
assert(resolution.symbol(live, atEnd(live), "atualizado"));
helperText = "va renomeado = true";
mutable.version++;
index.update(mutable);
assert.equal(resolution.symbol(live, atEnd(live), "atualizado"), null);
assert(
  parser.visibleSymbols(live, atEnd(live)).some((s) => s.name === "renomeado"),
);
index.close(mutable);
assert(
  parser
    .visibleSymbols(live, atEnd(live))
    .some((s) => s.name === "compartilhado"),
);
assert(
  !parser.visibleSymbols(live, atEnd(live)).some((s) => s.name === "renomeado"),
);
assert.equal(
  index.indexPaths([
    path.join(fixture, "helpers.jls"),
    path.join(fixture, "build/fake.jls"),
  ]),
  1,
);
assert(
  index
    .workspaceSymbols("som")
    .some((s) => s.name === "somar" && s.uri.fsPath.endsWith("helpers.jls")),
);
assert(index.getDocument(imported.uri));
index.dispose();
parser.setSourceIndex(null);
parser.clearAll();
assert(registry.types.DatabaseConnection && !registry.types.ImageObject);
console.log(
  "model: tokenizer, typed delimiters, runtime scopes, shadow identity, native/object return inference, real source imports, workspace cache/invalidation PASS",
);

// Native list/object methods come from the runtime contract table, including aliases.
for (const name of ["mapear", "map", "reduzir", "reduce", "particionar", "chunk"])
  assert(members("va values=[1,2,3]\nvalues.", "values")[name], name);
for (const name of ["clonarProfundo", "deepClone", "congelar", "freeze", "obterCaminho", "getPath"])
  assert(members('va user={nome:"Lucas"}\nuser.', "user")[name], name);
assert(members('va user={nome:"Lucas"}\nuser.', "user").nome);
assert(members('va values=[1,2]\nva copy=values.filter(func(n){return n>1})\ncopy.', "copy").map);
assert(members('va user={a:1}\nva copy=user.deepClone()\ncopy.', "copy").getPath);

// Native Strings preserve String and List<String>/List<Number> return inference.
for (const name of ["aparar", "trim", "titulo", "title", "formatar", "format"])
  assert(members('va nome="Lucas"\nnome.', "nome")[name], name);
assert(members('va parts="a,b".split(",")\nparts.', "parts").map);
assert(members('va parts="a,b".split(",")\nparts[1].', "parts[1]").upper);
assert(members('va n="a"[1]\nn.', "n").trim);
assert(members('va nome="a".trim()\nnome.', "nome").capitalize);
const multiStringTokens = tokenize('"""one "two"\n[]"""');
assert.equal(multiStringTokens.length, 1);
assert.equal(multiStringTokens[0].literal, 'one "two"\n[]');
assert(!names('va code="""va hidden=1\nmostrar(hidden)"""\n').includes("hidden"));
require("./jlb-manifest.test");
{
  const protoDoc = document('va name="abc"\nname.toString()');
  assert.equal(resolution.member(protoDoc, atEnd(protoDoc), "name.toString"), null);
  assert.equal(resolution.member(protoDoc, atEnd(protoDoc), "name.constructor"), null);
}
