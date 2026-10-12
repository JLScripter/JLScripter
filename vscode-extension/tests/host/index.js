const assert = require("assert");
const fs = require("fs");
const path = require("path");
const vscode = require("vscode");
const results = [];
const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
const label = (item) =>
  typeof item.label === "string" ? item.label : item.label.label;
async function replace(document, text) {
  const edit = new vscode.WorkspaceEdit();
  edit.replace(
    document.uri,
    new vscode.Range(
      new vscode.Position(0, 0),
      document.positionAt(document.getText().length),
    ),
    text,
  );
  assert(await vscode.workspace.applyEdit(edit));
  // applyEdit acknowledges the workbench edit before its document-change RPC
  // necessarily updates this Extension Host's TextDocument mirror.
  const normalize = (value) => value.replace(/\r\n/g, "\n");
  for (
    let i = 0;
    i < 200 && normalize(document.getText()) !== normalize(text);
    i++
  )
    await sleep(10);
  assert.equal(
    normalize(document.getText()),
    normalize(text),
    "TextDocument change RPC did not arrive",
  );
  return document.positionAt(document.getText().length);
}
async function completions(document, text) {
  const pos = await replace(document, text);
  const result = await vscode.commands.executeCommand(
    "vscode.executeCompletionItemProvider",
    document.uri,
    pos,
  );
  return result?.items || [];
}
async function check(name, test) {
  await test();
  results.push({ name, status: "PASS" });
  console.log("PASS " + name);
}
async function run() {
  const reportPath =
    process.env.JLS_EXTENSION_TEST_REPORT ||
    path.resolve(__dirname, "../../artifacts/extension-host.json");
  try {
    const extension = vscode.extensions.all.find(
      (e) => e.id.toLowerCase() === "eohlczin.jlscripter",
    );
    assert(extension, "JLScript extension not present in real Extension Host");
    await extension.activate();
    const document = await vscode.workspace.openTextDocument({
      language: "jls",
      content: "",
    });
    await vscode.window.showTextDocument(document);
    assert.equal(document.languageId, "jls");
    // Provider registration travels from Extension Host to the workbench by RPC.
    await sleep(300);
    await check("API only", async () => {
      const names = (await completions(document, "import #api\napi.")).map(
        label,
      );
      assert(
        names.includes("servidor"),
        "Missing servidor; actual completions: " + JSON.stringify(names),
      );
      for (const falseName of ["adb", "bluetooth", "sqlite", "if", "jls-api"])
        assert(!names.includes(falseName));
    });
    await check("dynamic import replacement", async () => {
      const names = (
        await completions(document, "import #connector\nconnector.")
      ).map(label);
      assert(names.includes("adb"));
      assert(!names.includes("servidor"));
    });
    await check("alias and original hidden", async () => {
      assert(
        (await completions(document, "import #api como app\napp."))
          .map(label)
          .includes("servidor"),
      );
      assert.equal(
        (await completions(document, "import #api como app\napi.")).length,
        0,
      );
    });
    await check("removed import", async () =>
      assert.equal((await completions(document, "api.")).length, 0),
    );
    await check("English return and aliases", async () => {
      const names = (
        await completions(
          document,
          "import [#file as files, #audio como som]\nfiles.",
        )
      ).map(label);
      assert(names.includes("readBytes"));
      const items = await completions(document, "func f() {\nret");
      assert(items.some((i) => label(i) === "return"));
      assert(
        !(await completions(document, "ret")).some(
          (i) => label(i) === "return",
        ),
      );
    });
    await check("composed audio object", async () => {
      const names = (
        await completions(
          document,
          'import [#file, #audio]\nlet sound = audio.fromBytes(file.readBytes("real.wav"))\nsound.',
        )
      ).map(label);
      for (const name of [
        "cut",
        "cortar",
        "toBytes",
        "paraBytes",
        "bitsPerSample",
        "bitsPorAmostra",
      ])
        assert(names.includes(name), name);
    });
    await check("WhatsApp without API and media contracts", async () => {
      const names = (
        await completions(document, "import #whatsapp\nwhatsapp.")
      ).map(label);
      for (const name of ["link", "ligacao", "open", "abrir"])
        assert(names.includes(name), name);
      const media = (
        await completions(
          document,
          "import #whatsapp\nlet client = whatsapp.create({})\nclient.message.",
        )
      ).map(label);
      assert(media.includes("sendAudio"));
      assert(media.includes("enviarAudio"));
    });
    await check("import list separates namespaces", async () => {
      const ui = (await completions(document, "import [#ui, #style]\nui.")).map(
        label,
      );
      const style = (
        await completions(document, "import [#ui, #style]\nstyle.")
      ).map(label);
      assert(ui.includes("window"));
      assert(!ui.includes("classe"));
      assert(style.includes("classe"));
      assert(!style.includes("window"));
    });
    await check("import hash replacement range", async () => {
      const items = await completions(document, "import #a");
      assert(items.some((i) => label(i) === "#api"));
      assert(items.some((i) => label(i) === "#audio"));
      assert(items.every((i) => label(i).startsWith("#a")));
      const api = items.find((i) => label(i) === "#api");
      assert.equal(api.range.start.character, 7);
    });
    await check("variable and function scopes", async () => {
      assert(
        (await completions(document, 'va usuario = "Lucas"\nusu'))
          .map(label)
          .includes("usuario"),
      );
      const names = (
        await completions(
          document,
          "func a() { va localA = 1 }\nfunc b(valor) {\n",
        )
      ).map(label);
      assert(!names.includes("localA"));
      assert(names.includes("valor"));
    });
    await check("PT EN keyword templates", async () => {
      for (const keyword of ["if", "se"]) {
        const items = await completions(document, keyword);
        const chosen = items.find((i) => label(i) === keyword);
        assert(chosen);
        assert(chosen.insertText.value.startsWith(keyword + " ("));
        assert(!chosen.insertText.value.includes("else"));
      }
    });
    await check("declaration context and formatted previews", async () => {
      const va = (await completions(document, "va")).find(
        (i) => label(i) === "va",
      );
      assert(va?.documentation.value.includes("```jls\nva nome = null\n```"));
      assert.equal((await completions(document, "va ")).length, 0);
      assert.equal((await completions(document, "va nom")).length, 0);
      const expression = (await completions(document, "va nome = ")).map(label);
      assert(expression.includes("null"));
      assert(!expression.includes("if"));
      assert(!expression.includes("va"));
    });
    await check("SQLite return object", async () => {
      const names = (
        await completions(
          document,
          'import #database como db\nva banco = db.sqlite("app.db")\nbanco.',
        )
      ).map(label);
      assert(names.includes("executar"));
      assert(names.includes("query"));
      assert(!names.includes("servidor"));
    });
    await check("native signature", async () => {
      const pos = await replace(
        document,
        'import #connector\nconnector.adb("127.0.0.1", ',
      );
      const help = await vscode.commands.executeCommand(
        "vscode.executeSignatureHelpProvider",
        document.uri,
        pos,
      );
      assert(help?.signatures[0]?.label.includes("address"));
      assert.equal(help.activeParameter, 1);
    });
    await check("local hover signature and definition", async () => {
      const pos = await replace(
        document,
        "func soma(a, b) { retorne a + b }\nsoma(10,",
      );
      const help = await vscode.commands.executeCommand(
        "vscode.executeSignatureHelpProvider",
        document.uri,
        pos,
      );
      assert(help?.signatures[0]?.label.startsWith("soma(a, b)"));
      assert.equal(help.activeParameter, 1);
      const point = new vscode.Position(1, 2);
      const hovers = await vscode.commands.executeCommand(
        "vscode.executeHoverProvider",
        document.uri,
        point,
      );
      assert(
        hovers.some((h) =>
          h.contents.some((c) =>
            (typeof c === "string" ? c : c.value || "").includes("soma(a, b)"),
          ),
        ),
      );
      const defs = await vscode.commands.executeCommand(
        "vscode.executeDefinitionProvider",
        document.uri,
        point,
      );
      assert(
        defs?.some((d) => (d.range || d.targetSelectionRange).start.line === 0),
      );
      const refs = await vscode.commands.executeCommand(
        "vscode.executeReferenceProvider",
        document.uri,
        point,
      );
      assert(refs?.length >= 2);
    });
    await check("unknown member and alias diagnostics", async () => {
      await replace(document, "import #api\napi.funcaoInventada()\napp.get()");
      let errors = [];
      for (let i = 0; i < 40; i++) {
        await sleep(100);
        errors = vscode.languages.getDiagnostics(document.uri);
        if (
          errors.some((e) => e.message.includes("funcaoInventada")) &&
          errors.some((e) => e.message.includes("app"))
        )
          break;
      }
      assert(errors.some((e) => e.message.includes("funcaoInventada")));
      assert(errors.some((e) => e.message.includes("app")));
    });
    await check("semantic tokens and document symbols", async () => {
      await replace(
        document,
        "func soma(a, b) { retorne a + b }\nva n = soma(1, 2)",
      );
      const semantic = await vscode.commands.executeCommand(
        "vscode.provideDocumentSemanticTokens",
        document.uri,
      );
      assert(semantic?.data?.length > 0);
      const symbols = await vscode.commands.executeCommand(
        "vscode.executeDocumentSymbolProvider",
        document.uri,
      );
      assert(symbols.some((s) => s.name === "soma"));
      assert(symbols.some((s) => s.name === "n"));
    });
    await check(
      "semantic rename preserves string and object members",
      async () => {
        await replace(
          document,
          'va nome = 1\nmostrar(nome)\nva obj = { nome: 2 }\nmostrar("nome")\nobj.nome',
        );
        const edit = await vscode.commands.executeCommand(
          "vscode.executeDocumentRenameProvider",
          document.uri,
          new vscode.Position(0, 4),
          "usuario",
        );
        assert(edit);
        assert.equal(edit.get(document.uri).length, 2);
        assert(await vscode.workspace.applyEdit(edit));
        const text = document.getText();
        assert(text.includes("va usuario = 1"));
        assert(text.includes("mostrar(usuario)"));
        assert(text.includes("{ nome: 2 }"));
        assert(text.includes('"nome"'));
        assert(text.includes("obj.nome"));
      },
    );
    await check("source import definitions and workspace symbols", async () => {
      const uri = vscode.Uri.file(
        path.join(__dirname, "workspace/intellisense.jls"),
      );
      const source = await vscode.workspace.openTextDocument(uri);
      await vscode.window.showTextDocument(source);
      await replace(
        source,
        'import "./helpers.jls"\nsomaImportada(1, 2)\nvalorImportado',
      );
      const definitions = await vscode.commands.executeCommand(
        "vscode.executeDefinitionProvider",
        uri,
        new vscode.Position(1, 3),
      );
      assert(
        definitions?.some((d) =>
          (d.uri || d.targetUri).fsPath.endsWith("helpers.jls"),
        ),
      );
      const importDefinition = await vscode.commands.executeCommand(
        "vscode.executeDefinitionProvider",
        uri,
        new vscode.Position(0, 13),
      );
      assert(
        importDefinition?.some((d) =>
          (d.uri || d.targetUri).fsPath.endsWith("helpers.jls"),
        ),
      );
      const symbols = await vscode.commands.executeCommand(
        "vscode.executeWorkspaceSymbolProvider",
        "somaImportada",
      );
      assert(symbols?.some((s) => s.name === "somaImportada"));
      const references = await vscode.commands.executeCommand(
        "vscode.executeReferenceProvider",
        uri,
        new vscode.Position(1, 3),
      );
      assert(references?.some((r) => r.uri.fsPath.endsWith("helpers.jls")));
      assert(
        references?.some((r) => r.uri.fsPath.endsWith("intellisense.jls")),
      );
    });
    await check(
      "configuration disables providers and diagnostics",
      async () => {
        const config = vscode.workspace.getConfiguration("jls");
        try {
          await config.update(
            "intellisense.enabled",
            false,
            vscode.ConfigurationTarget.Global,
          );
          assert.equal(
            (await completions(document, "import #api\napi.")).length,
            0,
          );
          await config.update(
            "diagnostics.enabled",
            false,
            vscode.ConfigurationTarget.Global,
          );
          await replace(document, "import #api\napi.funcaoInventada()");
          await sleep(200);
          assert.equal(vscode.languages.getDiagnostics(document.uri).length, 0);
        } finally {
          await config.update(
            "intellisense.enabled",
            undefined,
            vscode.ConfigurationTarget.Global,
          );
          await config.update(
            "diagnostics.enabled",
            undefined,
            vscode.ConfigurationTarget.Global,
          );
        }
      },
    );
    const report = {
      status: "PASS",
      vscode: vscode.version,
      extension: extension.packageJSON.version,
      extensionPath: extension.extensionPath,
      tests: results,
    };
    fs.mkdirSync(path.dirname(reportPath), { recursive: true });
    fs.writeFileSync(reportPath, JSON.stringify(report, null, 2));
  } catch (error) {
    fs.mkdirSync(path.dirname(reportPath), { recursive: true });
    fs.writeFileSync(
      reportPath,
      JSON.stringify(
        { status: "FAIL", tests: results, error: error.stack },
        null,
        2,
      ),
    );
    throw error;
  }
}
module.exports = { run };
