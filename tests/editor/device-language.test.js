const assert = require("assert");
const fs = require("fs");
const path = require("path");
const api = require("../../vscode-extension/language/registry/api-tree");

assert(api.imports.includes("connector"));
assert(api.imports.includes("mobile"));
assert(!api.imports.includes("conector"));
assert(!api.roots.conector);
assert(api.roots.connector.children.usb.children.list);
assert(api.roots.mobile.children.conectar);
assert(api.roots.mobile.children.connect);
assert(api.roots.connector.children.ip.children.pair);
assert(api.roots.connector.children.adb);
assert(api.roots.connector.children.adbPair);
assert(api.roots.connector.children.adbDevices);

const snippets = JSON.parse(
  fs.readFileSync(path.resolve(__dirname, "../../vscode-extension/snippets/jls.json"), "utf8"),
);
assert(snippets["Conectar Android por USB"]);
assert(snippets["Conectar Android por ADB"]);
assert(snippets["Parear Android por IP"]);
assert(snippets["Conexão TCP genérica"]);
assert(snippets["Listar dispositivos ADB"]);
assert(snippets["Listar dispositivos"]);

const grammar = fs.readFileSync(
  path.resolve(__dirname, "../../vscode-extension/syntaxes/jls.tmLanguage.json"),
  "utf8",
);
// Imports are highlighted generically: grammar must not duplicate the registry.
assert(grammar.includes("entity.name.namespace"));
assert(!grammar.includes("conector|connector"));

console.log(
  "device-language: connector/mobile imports, completions, snippets and grammar validated",
);
