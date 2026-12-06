// Actual Extension Host and editor. Keyboard actions are performed against this isolated window.
const vscode = require("vscode");
const fs = require("node:fs");
const path = require("node:path");
const assert = require("node:assert/strict");
const delay = ms => new Promise(resolve => setTimeout(resolve, ms));

exports.run = async () => {
  const root = process.env.JLS_COPILOT_UI_PROJECT;
  const progress = path.join(root, "progress.json");
  const cases = [];
  const stage = name => fs.writeFileSync(progress, JSON.stringify({ stage: name, cases }, null, 2));
  const until = async (condition, label) => {
    const deadline = Date.now() + 150000;
    while (Date.now() < deadline) { if (condition()) return; await delay(100); }
    throw new Error("UI verification timed out: " + label);
  };
  const open = async (name, content, untitled = false) => {
    let doc;
    if (untitled) doc = await vscode.workspace.openTextDocument({ language: "jls", content });
    else {
      const file = path.join(root, name + ".jls"); fs.writeFileSync(file, content);
      doc = await vscode.workspace.openTextDocument(file);
    }
    const editor = await vscode.window.showTextDocument(doc);
    const end = doc.positionAt(content.length); editor.selection = new vscode.Selection(end, end);
    return { doc, editor };
  };
  try {
    let current = await open("copilot-tab", "va nome = ");
    await vscode.extensions.getExtension("EohLczin.jlscripter").activate();
    // Only this disposable profile and synthetic code to a controlled loopback model.
    // Consent UI is mocked by the test; no user's security/privacy setting is changed.
    const original = vscode.window.showInformationMessage;
    vscode.window.showInformationMessage = async (message, options, ...items) => items.includes("Ativar neste workspace") ? "Ativar neste workspace" : undefined;
    try { await vscode.commands.executeCommand("jls.ai.enableCopilot"); }
    finally { vscode.window.showInformationMessage = original; }
    assert.equal(vscode.workspace.getConfiguration("editor", { uri: current.doc.uri, languageId: "jls" }).get("inlineSuggest.enabled"), true);
    stage("accept-with-tab");
    await vscode.commands.executeCommand("editor.action.inlineSuggest.trigger");
    await until(() => current.doc.getText() === 'va nome = "Lucas"', "Tab must accept the visible AI suggestion");
    cases.push("PASS: physical Tab accepted the AI completion");

    current = await open("copilot-ignore", "va nome = ");
    stage("keep-typing");
    await vscode.commands.executeCommand("editor.action.inlineSuggest.trigger");
    await until(() => current.doc.getText() === "va nome = 42", "typing 42 must ignore the proposed string");
    await delay(1000);
    assert.equal(current.doc.getText(), "va nome = 42");
    cases.push("PASS: continued typing did not apply the AI suggestion");

    current = await open("copilot-untitled", "va cor = ", true);
    stage("untitled-tab");
    await vscode.commands.executeCommand("editor.action.inlineSuggest.trigger");
    await until(() => current.doc.getText() === 'va cor = "azul"', "Tab must also work in an unsaved JLScript document");
    cases.push("PASS: physical Tab accepted an AI suggestion in an unsaved document");

    current = await open("copilot-normal-tab", "");
    stage("normal-tab");
    await vscode.commands.executeCommand("editor.action.inlineSuggest.hide");
    await until(() => current.doc.getText() === "    ", "Tab without an inline suggestion must remain indentation");
    cases.push("PASS: Tab without an AI suggestion retained normal indentation");
    stage("complete");
  } catch (error) {
    fs.writeFileSync(progress, JSON.stringify({ stage: "failed", cases, error: error.stack }, null, 2));
    throw error;
  }
};
