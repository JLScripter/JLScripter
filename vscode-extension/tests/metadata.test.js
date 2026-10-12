"use strict";

const assert = require("assert");
const fs = require("fs");
const path = require("path");
const {
  generate,
  tokenize,
  args,
} = require("../scripts/generate-library-metadata");
const registry = require("../language/registry/library-registry");
const generated = JSON.parse(
  fs.readFileSync(
    path.join(__dirname, "../generated/library-metadata.json"),
    "utf8",
  ),
);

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
assert.deepStrictEqual(registry.globals.slice().sort(), [
  "system",
  "tempo",
  "time",
]);
assert.strictEqual(registry.imports.length, 28);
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
  expectedBuiltins.sort(),
);
for (const name of [
  "async",
  "await",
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
assert.strictEqual(
  registry.getRoot("image").children.open.returnType,
  "ImageObject",
);
assert.strictEqual(
  registry.getRoot("audio").children.open.returnType,
  "WavAudio",
);
assert.deepStrictEqual(
  registry.getRoot("audio").children.open.parameters[0].aliases,
  ["caminho"],
);
assert.deepStrictEqual(
  registry
    .getType("WavAudio")
    .children.cut.parameters.map((p) => [p.name, p.aliases]),
  [
    ["start", ["inicio"]],
    ["end", ["fim"]],
  ],
);
assert.strictEqual(
  registry.getType("WavAudio").children.cut.acceptsNamed,
  true,
);
assert.deepStrictEqual(
  registry.getType("WavAudio").children.save.parameters[0].aliases,
  ["caminho"],
);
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
assert.strictEqual(
  registry.getType("ImageObject").children.width.kind,
  "property",
);
assert.strictEqual(
  registry.getType("ImageObject").children.width.valueType,
  "number",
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
assert(
  !Object.hasOwn(registry.builtins.chat, "maxArgs"),
  "Permissive builtin must not invent an upper arity diagnostic",
);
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
console.log(
  `metadata: ${registry.imports.length} real official imports, ${registry.keywordNames.length} lexer keywords, ${registry.builtinNames.length} runtime builtins, ${Object.keys(registry.types).length} returned/native object interfaces`,
);
