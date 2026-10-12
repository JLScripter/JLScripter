const assert = require("assert");
const fs = require("fs");
const path = require("path");
const api = require("../language/registry/api-tree");

// TimeModule::criar registers both sets on the shared runtime module.
const methods = ["agora", "depois", "cada", "now", "after", "every"].sort();
assert.deepEqual(Object.keys(api.roots.tempo.children).sort(), methods);
assert.deepEqual(Object.keys(api.roots.time.children).sort(), methods);

const snippets = JSON.parse(
  fs.readFileSync(path.resolve(__dirname, "../snippets/jls.json"), "utf8"),
);
assert(snippets["Esperar duração"]);
assert(snippets["Executar depois"]);
assert(snippets["Executar a cada intervalo"]);

const grammar = fs.readFileSync(
  path.resolve(__dirname, "../syntaxes/jls.tmLanguage.json"),
  "utf8",
);
assert(grammar.includes("milissegundos"));
assert(grammar.includes("day|days"));

console.log("time-language: aliases, modules, snippets and grammar validated");
