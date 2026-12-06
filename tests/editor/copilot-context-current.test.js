const assert = require("node:assert/strict");
const Module = require("node:module");
const load = Module._load;
Module._load = function (name, ...args) {
  if (name === "vscode") return {};
  return load.call(this, name, ...args);
};
const extension = require("../../vscode-extension/extension");
Module._load = load;
const vscode = { workspace: { isTrusted: true }, Range: class {},
  InlineCompletionItem: class { constructor(text, range) { this.insertText = text; this.range = range; } } };
const { createProvider } = require("../../vscode-extension-tools/execution/ai-inline");
// Extracting context does not execute the document or send it to a provider.
const registry = require("../../vscode-extension/language/registry/library-registry");
assert.ok(registry.getRoot("api").children);
const doc = { languageId: "jls", version: 1, uri: { scheme: "file", toString: () => "file:///test.jls" },
  getText: () => "import #api\napi.", offsetAt: () => 16, lineAt: () => ({ text: "api." }) };
(async () => {
  let seen;
  const provider = createProvider(vscode, () => true, async (prefix, suffix, token, source) => {
    seen = { prefix, source }; return { text: "get()", replace_line: false };
  });
  const items = await provider.provideInlineCompletionItems(doc, { line: 1, character: 4 }, {}, {});
  assert.equal(items[0].insertText, "get()");
  assert.equal(seen.source, doc.getText());
  assert.ok(seen.prefix.includes("import #api"));
  assert.ok(extension.activate);
  console.log("PASS current Copilot provider sends document context and returns an inline proposal");
})().catch(error => { console.error(error); process.exitCode = 1; });
