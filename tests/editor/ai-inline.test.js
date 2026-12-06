const assert = require("node:assert/strict");
const { EventEmitter } = require("node:events");
const { createProvider, createItem, register, NativeCopilotClient } = require("../../vscode-extension-tools/execution/ai-inline");
const api = {
  workspace: { isTrusted: true },
  Range: class { constructor(...args) { this.args = args; } },
  InlineCompletionItem: class { constructor(insertText, range) { Object.assign(this, { insertText, range }); } },
};
const document = (text = "mostra(1)") => ({
  uri: { scheme: "file", toString: () => "file:///test.jls" }, version: 1,
  languageId: "jls", getText: () => text, offsetAt: pos => pos.character,
  lineAt: () => ({ text }),
});
async function main() {
  let calls = 0; let answer = { text: "mostrar(1)", replace_line: true };
  let seenSource = "";
  const request = async (prefix, suffix, token, languageContext) => {
    calls++;
    seenSource = languageContext || "";
    return answer;
  };
  const doc = document(); const position = { line: 0, character: 9 };
  assert.deepEqual(await createProvider(api, () => false, request).provideInlineCompletionItems(doc, position, {}, {}), []);
  assert.equal(calls, 0);
  const provider = createProvider(api, () => true, request);
  const result = await provider.provideInlineCompletionItems(doc, position, {}, {});
  assert.equal(result[0].insertText, "mostrar(1)");
  assert.equal(seenSource, doc.getText());
  assert.equal(result[0].filterText, "mostra(1)");
  assert.deepEqual(result[0].range.args, [0, 0, 0, 9]);
  assert.equal(doc.getText(), "mostra(1)"); // Suggestion is never applied by the provider.
  await provider.provideInlineCompletionItems(doc, position, {}, {});
  assert.equal(calls, 1); // per-version bounded cache
  api.workspace.isTrusted = false;
  assert.deepEqual(await provider.provideInlineCompletionItems(doc, position, {}, {}), []);
  api.workspace.isTrusted = true;
  assert.deepEqual(await provider.provideInlineCompletionItems({ ...doc, languageId: "plaintext" }, position, {}, {}), []);
  // Only JLScript documents are eligible in this version.
  for (const languageId of ["jls", "jlscript", "python", "javascript", "javascriptreact", "typescript", "typescriptreact", "html", "css", "scss", "cpp", "c"]) {
    const langDoc = { ...document("x"), languageId };
    const items = await createProvider(api, () => true, async () => ({ text: "y", replace_line: false })).provideInlineCompletionItems(langDoc, { line: 0, character: 1 }, {}, {});
    assert.equal(items.length, ["jls", "jlscript"].includes(languageId) ? 1 : 0, languageId);
  }
  assert.deepEqual(await provider.provideInlineCompletionItems(doc, position, {}, { isCancellationRequested: true }), []);
  const fallbackProvider = createProvider(api, () => true, async () => { throw new Error("offline"); }, () => {}, () => {}, { fallback: () => [{ insertText: "local" }] });
  assert.equal((await fallbackProvider.provideInlineCompletionItems(doc, position, {}, {}))[0].insertText, "local");
  const blocked = createProvider(api, () => true, () => { throw new Error("must not request"); }, () => {}, () => {}, { isCodeAt: () => false });
  assert.deepEqual(await blocked.provideInlineCompletionItems(doc, position, {}, {}), []);
  const longLine = document("x".repeat(4001));
  assert.deepEqual(await createProvider(api, () => true, request).provideInlineCompletionItems(longLine, { line: 0, character: 4001 }, {}, {}), []);
  const stale = document();
  const pending = createProvider(api, () => true, request).provideInlineCompletionItems(stale, position, {}, {});
  stale.version++;
  assert.deepEqual(await pending, []);
  answer = { text: 'ar("Oi")', replace_line: false };
  const continuation = await createProvider(api, () => true, request).provideInlineCompletionItems(document("mostr"), { line: 0, character: 5 }, {}, {});
  assert.equal(continuation[0].insertText, 'ar("Oi")');
  assert.equal(continuation[0].range.args.length, 2);
  const selectedRange = { start: { line: 0, character: 0 }, end: { line: 0, character: 5 } };
  const item = createItem(api, document("mostr"), { line: 0, character: 5 },
    { selectedCompletionInfo: { range: selectedRange, text: "mostrar" } }, { text: 'ar("Oi")', replace_line: false });
  assert.equal(item.insertText, 'mostrar("Oi")'); assert.equal(item.range, selectedRange);
  const suffixItem = createItem(api, document("mostrar()"), { line: 0, character: 8 }, {}, { text: '"Oi")', replace_line: false });
  assert.equal(suffixItem.insertText, '"Oi"');
  assert.equal(createItem(api, document("mostr"), { line: 0, character: 5 }, { selectedCompletionInfo: { range: selectedRange, text: "func" } }, { text: 'ar(1)', replace_line: false }), null);
  const untitled = document("mostr"); untitled.uri.scheme = "untitled";
  assert.equal((await createProvider(api, () => true, request).provideInlineCompletionItems(untitled, { line: 0, character: 5 }, {}, {})).length, 1);
  let cancelledCalls = 0;
  const retried = createProvider(api, () => true, async () => ++cancelledCalls === 1 ? null : { text: "x", replace_line: false });
  await retried.provideInlineCompletionItems(doc, position, {}, {});
  assert.equal((await retried.provideInlineCompletionItems(doc, position, {}, {})).length, 1);
  assert.equal(cancelledCalls, 2);
  answer = { text: "bad\x1bcommand", replace_line: true };
  assert.deepEqual(await createProvider(api, () => true, request).provideInlineCompletionItems(doc, position, {}, {}), []);

  // Exercise native JSON protocol without launching a model or network provider.
  const child = new EventEmitter();
  child.stdout = new EventEmitter(); child.stderr = new EventEmitter();
  child.stdin = new EventEmitter();
  const sent = [];
  child.stdin.write = line => sent.push(JSON.parse(line));
  child.stdin.end = () => child.emit("exit");
  const client = new NativeCopilotClient("jls.exe", "workspace", (exe, args, options) => {
    assert.equal(exe, "jls.exe");
    assert.deepEqual(args, ["--no-color", "ai", "copilot-worker"]);
    assert.equal(options.shell, false);
    return child;
  });
  const core = require("../../vscode-extension-tools/core-api");
  const source = "import #calc\ncalc.";
  core.connect({ version: 1, processResult() {}, copilotContext(value) {
    assert.equal(value, source);
    return JSON.stringify({language: "JLScript"});
  }});
  const context = core.copilotContext(source);
  const first = client.request("mostr", "", {}, 60, context);
  assert.equal(sent[0].language_context, context);
  assert.equal(sent[0].approved, true);
  const second = client.request("newer", "", {}, 60, context);
  assert.equal(await first, null);
  assert.deepEqual(sent[1], {id: 1, cancel: true});
  child.stdout.emit("data", Buffer.from(JSON.stringify({id: 2, type: "suggestion", text: "x", replace_line: false}) + "\n"));
  assert.equal((await second).text, "x");
  client.dispose();

  // Persisted consent and language-scoped VS Code settings are part of activation.
  const saved = new Map(); const commands = new Map(); const settings = new Map([["jls.ai.inline.enabled", false], ["editor.inlineSuggest.enabled", false]]);
  let approvals = 0; const changes = [];
  const disposable = () => ({ dispose() {} });
  const realApi = {
    ConfigurationTarget: { Workspace: 2, Global: 1 }, StatusBarAlignment: { Right: 2 },
    workspace: {
      isTrusted: true, workspaceFolders: [{ uri: { fsPath: "workspace" } }],
      getConfiguration: (section, scope) => ({
        get: (key, fallback) => settings.has(section + "." + key) ? settings.get(section + "." + key) : fallback,
        update: async (key, value, target, override) => { settings.set(section + "." + key, value); changes.push({ section, key, value, target, override, scope }); },
      }),
      onDidChangeConfiguration: disposable,
    },
    window: {
      activeTextEditor: { document: doc }, onDidChangeActiveTextEditor: disposable,
      createOutputChannel: () => ({ appendLine() {}, dispose() {} }),
      createStatusBarItem: () => ({ show() {}, hide() {}, dispose() {} }),
      showInformationMessage: async () => { approvals++; return "Ativar neste workspace"; }, showWarningMessage() {},
    },
    commands: {
      registerCommand: (id, callback) => { commands.set(id, callback); return { dispose: () => commands.delete(id) }; },
      executeCommand: async () => {},
    },
    languages: { registerInlineCompletionItemProvider: disposable },
  };
  const ctx = () => ({ subscriptions: [], workspaceState: { get: (key, fallback) => saved.has(key) ? saved.get(key) : fallback, update: async (key, value) => saved.set(key, value) } });
  const firstContext = ctx(); const controller = register(realApi, firstContext, () => "jls.exe");
  assert.equal(controller.enabled(), false);
  await commands.get("jls.ai.enableCopilot")(); assert.equal(controller.enabled(), true);
  // Public JLS AI command IDs.
  assert.ok(commands.has("jls.ai.enableCopilot")); assert.ok(commands.has("jls.ai.disableCopilot")); assert.ok(commands.has("jls.ai.toggleCopilot"));
  assert.ok(changes.some(change => change.section === "editor" && change.override === true && change.scope.languageId === "jls"));
  firstContext.subscriptions.forEach(value => value.dispose());
  const secondContext = ctx(); const restored = register(realApi, secondContext, () => "jls.exe");
  assert.equal(restored.enabled(), true); assert.equal(approvals, 1);
  await commands.get("jls.ai.disableCopilot")(); assert.equal(restored.enabled(), false);
  assert.equal(saved.get("jls.ai.copilotConsent.v1"), false);
  secondContext.subscriptions.forEach(value => value.dispose());
  console.log("PASS JLScopilot native protocol (mock): consent, typo proposals, continuation, stale document, cancellation, cache and owned worker");
}
main().catch(error => { console.error(error); process.exitCode = 1; });
