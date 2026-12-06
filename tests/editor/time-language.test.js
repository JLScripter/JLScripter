const assert = require("assert");
const fs = require("fs");
const path = require("path");
const api = require("../../vscode-extension/language/registry/api-tree");

// TimeModule::criar registers both sets on the shared runtime module.
const methods = ["agora", "depois", "cada", "now", "after", "every", "formatarHora", "formatHour"].sort();
assert.deepEqual(Object.keys(api.roots.tempo.children).sort(), methods);
assert.deepEqual(Object.keys(api.roots.time.children).sort(), methods);
assert.equal(api.roots.tempo.children.formatarHora.returnType,"string");
assert.equal(api.roots.time.children.formatHour.maxArgs,1);

const snippets = JSON.parse(
  fs.readFileSync(path.resolve(__dirname, "../../vscode-extension/snippets/jls.json"), "utf8"),
);
assert(snippets["Esperar duração"]);
assert(snippets["Executar depois"]);
assert(snippets["Executar a cada intervalo"]);

const grammar = fs.readFileSync(
  path.resolve(__dirname, "../../vscode-extension/syntaxes/jls.tmLanguage.json"),
  "utf8",
);
assert(grammar.includes("milissegundos"));
assert(grammar.includes("day|days"));

console.log("time-language: aliases, modules, snippets and grammar validated");
