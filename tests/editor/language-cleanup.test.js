const assert = require("assert");
const fs = require("fs");
const path = require("path");
const parser = require("../../vscode-extension/language/model/parser");
const api = require("../../vscode-extension/language/registry/api-tree");

const model = parser.analyzeText(
  "import #math como calc\nimport [#json, #api como http]",
);
assert.equal(model.aliases.get("calc"), "math");
assert.equal(model.aliases.get("http"), "api");

for (const removed of ["sql", "jlai", "conector", "matematica", "sistema"])
  assert(!api.imports.includes(removed));
for (const current of ["compiler", "compilador"])
  assert(api.imports.includes(current), `missing official module #${current}`);

const grammar = fs.readFileSync(
  path.resolve(__dirname, "../../vscode-extension/syntaxes/jls.tmLanguage.json"),
  "utf8",
);
for (const removed of [
  "importa",
  "importe",
  "apelido",
  "privado",
  "biblioteca",
])
  assert(!grammar.includes(removed));

const snippets = fs.readFileSync(
  path.resolve(__dirname, "../../vscode-extension/snippets/jls.json"),
  "utf8",
);
for (const removed of [
  "importa #",
  "importe #",
  "usar(#",
  "class Pack",
  "info{",
])
  assert(!snippets.includes(removed));

console.log(
  "language-cleanup: official imports and removed legacy surface validated",
);
