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
    path.resolve(__dirname, "../../../artifacts/extension-host.json");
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
    await check("language extension owns only execution and editing", async () => {
      const contributed = extension.packageJSON.contributes.commands.map(item => item.command).sort();
      for (const name of ["ajuda", "executar", "parar", "preview", "previewWasm", "distWasm", "build", "check"])
        assert(contributed.includes("jls." + name));
      const commands = await vscode.commands.getCommands(true);
      assert(!commands.includes("jls.executarIA"));
      assert(!commands.includes("jls.ai.enableCopilot"));
      assert(!extension.packageJSON.contributes.terminal);
    });
    await check("accepting completion preserves the existing call", async () => {
      await replace(document, 'mostrar("oi")');
      const result = await vscode.commands.executeCommand("vscode.executeCompletionItemProvider", document.uri, new vscode.Position(0, 3));
      const completion = result.items.find(item => label(item) === "mostrar");
      assert(completion);
      assert.equal(completion.range.end.character, 7);
      assert.equal(completion.insertText, "mostrar");
      const edit = new vscode.WorkspaceEdit();
      edit.replace(document.uri, completion.range, completion.insertText);
      assert(await vscode.workspace.applyEdit(edit));
      await sleep(30);
      assert.equal(document.getText(), 'mostrar("oi")');
    });
    // Provider registration travels from Extension Host to the workbench by RPC.
    await sleep(300);
    await check("Universal modules and native/WASM window catalogs", async () => {
      const importItems = (await completions(document, "import #ico")).map(label);
      assert(importItems.some(name => name.replace(/^#/, "") === "icons"));
      const source = "import #ui\nva app = ui.janela()\napp.";
      assert(!(await completions(document, source)).map(label).includes("request"));
      const config = vscode.workspace.getConfiguration("jls", document.uri);
      await config.update("intellisense.backend", "wasm", vscode.ConfigurationTarget.Global);
      try {
        const names = (await completions(document, source)).map(label);
        for (const name of ["request", "route", "uiAppend", "store"]) assert(names.includes(name), name);
        assert(!names.includes("exportHtml"));
      } finally {
        await config.update("intellisense.backend", undefined, vscode.ConfigurationTarget.Global);
      }
    });
    await check("JLB official completion, hover and source navigation", async () => {
      const jlb = vscode.extensions.getExtension("jlscripter.jlscript-jlb");
      assert(jlb);
      await jlb.activate();
      const root = process.env.JLS_TEST_PROJECT;
      fs.writeFileSync(path.join(root, "entrada.jls"), 'mostrar("JLB")');
      const manifest = path.join(root, "biblioteca.jlb");
      fs.writeFileSync(manifest, 'imports {\n    #icons: "icones"\n}\nJLScript(src="entrada.jls");\n');
      const jlbDoc = await vscode.workspace.openTextDocument(manifest);
      assert.equal(jlbDoc.languageId, "jlb");
      const suggestions = await vscode.commands.executeCommand("vscode.executeCompletionItemProvider", jlbDoc.uri, new vscode.Position(1, 8));
      assert(suggestions.items.some(item => label(item) === "#icons"));
      const hover = await vscode.commands.executeCommand("vscode.executeHoverProvider", jlbDoc.uri, new vscode.Position(1, 8));
      assert(hover.some(item => item.contents.some(part => part.value?.includes("#icons"))));
      const definitions = await vscode.commands.executeCommand("vscode.executeDefinitionProvider", jlbDoc.uri, new vscode.Position(3, 18));
      assert(definitions.some(item => (item.uri || item.targetUri).fsPath.endsWith("entrada.jls")));
    });
    await check("JLB and Check execute through the installed runtime", async () => {
      const root = process.env.JLS_TEST_PROJECT;
      const source = path.join(root, "editor-task.jls");
      const manifest = path.join(root, "editor-task.jlb");
      fs.writeFileSync(source, 'mostrar("JLB")\n');
      fs.writeFileSync(manifest, 'imports { #json }\nJLScript(src="editor-task.jls");\n');
      async function runTask(file, command) {
        await vscode.window.showTextDocument(await vscode.workspace.openTextDocument(file));
        let listener, timer;
        try {
          const exit = new Promise(resolve => {
            timer = setTimeout(() => resolve("timeout"), 18000);
            listener = vscode.tasks.onDidEndTaskProcess(event => {
              if (event.execution.task.source === "JLScript") resolve(event.exitCode);
            });
          });
          await vscode.commands.executeCommand(command);
          assert.equal(await exit, 0, command);
        } finally {
          clearTimeout(timer);
          listener?.dispose();
        }
      }
      await runTask(manifest, "jlb.run");
      await runTask(source, "jls.check");
      await vscode.window.showTextDocument(document);
    });
    await check("Question Hover reads a nested subcondition with a string", async () => {
      const expression = 'se (normalizar("a ou b") == "x"?) { mostrar("ok") }';
      await replace(document, expression);
      const result = await vscode.commands.executeCommand("vscode.executeHoverProvider",
        document.uri, document.positionAt(expression.indexOf("?")));
      assert(result.some(item => item.contents.some(part => part.value?.includes('normalizar("a ou b") == "x"'))));
    });
    await check("UI window factory and returned object completion", async () => {
      for (const text of ['import #ui\nva app=ui.janela()\napp.', 'import #ui as tela\nva app=tela.window()\napp.']) {
        const names=(await completions(document,text)).map(label);
        for (const name of ['titulo','title','ui','style','abrir','open']) assert(names.includes(name), name);
      }
    });
    await check("UI elements and restricted attributes", async () => {
      const base='import #ui\nva app=ui.janela()\napp.ui({\n';
      assert((await completions(document,base+'bu')).some(item=>label(item)==='button'));
      assert((await completions(document,base+'input(pla')).some(item=>label(item)==='placeholder'));
      assert(!(await completions(document,base+'h1(dis')).some(item=>label(item)==='disabled'));
      assert.deepEqual((await completions(document,base+'select {\n ')).map(label).sort(),['optgroup','option']);
    });
    await check("UI stylesheet uses all runtime property aliases", async () => {
      assert((await completions(document,'import #ui\nva app=ui.window()\napp.style({ .card {\n borderR')).some(item=>label(item)==='borderRadius'));
    });
    await check("parameter help renders Markdown and useful UI documentation", async () => {
      const pos=await replace(document,'import #ui\nui.janela(');
      const help=await vscode.commands.executeCommand('vscode.executeSignatureHelpProvider',document.uri,pos);
      assert(help?.signatures.length);
      const doc=help.signatures[0].documentation;
      assert.equal(typeof doc,'object','Signature documentation must be MarkdownString, not plain text');
      assert(doc.value.includes('Cria uma janela nativa'));
      assert(doc.value.includes('**Exemplo**'));
    });
    await check("semantic colors include UI elements and library methods", async () => {
      await replace(document,'import #ui\nva app=ui.janela()\napp.ui({ main { button("Oi") } })');
      const semantic=await vscode.commands.executeCommand('vscode.provideDocumentSemanticTokens',document.uri);
      assert(semantic?.data.length);
      const scopes=extension.packageJSON.contributes.semanticTokenScopes.find(item=>item.language==='jls').scopes;
      assert(scopes.method.length && scopes.type.length && scopes.property.length);
    });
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
    await check("official modules and WhatsApp callback completions", async () => {
      const root = (await completions(document, "import #whatsapp como zap\nzap.")).map(label);
      for (const name of ["abrirConversa", "openChat", "cliente"]) assert(root.includes(name), name);
      assert(!root.includes("criarPasta"));
      const message = (await completions(document, "import #whatsapp\nva zap=whatsapp.cliente({})\nzap.mensagem(fluxo func(msg){\nmsg.")).map(label);
      assert(message.includes("responder"));
      assert(!message.includes("enviarLocalizacao"));
      const fs = (await completions(document, "import #fs\nfs.")).map(label);
      assert(fs.includes("observar"));
      assert(!fs.includes("abrirConversa"));
    });
    await check("imported API discovery inserts the scoped alias", async () => {
      const items=await completions(document,"import #math como calc\nrai");
      const sqrt=items.find(item=>label(item)==="calc.raiz");
      assert(sqrt,"Imported methods must be discoverable by their own prefix");
      assert(sqrt.insertText.value.startsWith("calc.raiz("));
      assert(sqrt.detail.endsWith(" · #math"));
      assert(!items.some(item=>label(item)==="math.raiz"));
      const withoutImport=await completions(document,"rai");
      assert(!withoutImport.some(item=>label(item).endsWith(".raiz")));
      const shadowed=await completions(document,"import #math as calc\nva calc = {}\nrai");
      assert(!shadowed.some(item=>label(item)==="calc.raiz"));
    });
    await check("alias alongside global native API", async () => {
      assert(
        (await completions(document, "import #api como app\napp."))
          .map(label)
          .includes("servidor"),
      );
      assert((await completions(document, "import #api como app\napi.")).map(label).includes("get"));
    });
    await check("native API without import", async () => {
      const names=(await completions(document,"api.")).map(label);
      for(const name of ["get","post","put","patch","delete","req","server"])assert(names.includes(name),name);
    });
    await check("native ApiClient members", async () => {
      const names=(await completions(document,'va backend = api("http://127.0.0.1:8787")\nbackend.')).map(label);
      for(const name of ["cfg","get","post","req"])assert(names.includes(name),name);
    });
    await check("native await response in PT and EN", async () => {
      for(const [flow,wait] of [["fluxo","aguarda"],["async","await"]]) {
        const names=(await completions(document,`${flow} func main(){\nva res = ${wait} api.get("http://127.0.0.1:8787")\nres.`)).map(label);
        for(const name of ["status","headers","dados","data","json","bytes"])assert(names.includes(name),name);
      }
    });
    await check("native pipeline callback types", async () => {
      const response=(await completions(document,'api.get("http://127.0.0.1:8787").then(func(res){\nres.')).map(label);
      assert(response.includes("status")&&response.includes("headers"));
      const error=(await completions(document,'api.get("http://127.0.0.1:8787").pegar(func(e){\ne.')).map(label);
      assert(error.includes("message")&&error.includes("timeout"));
    });
    await check("native POST signature", async () => {
      const pos=await replace(document,'api.post("http://127.0.0.1:8787",');
      const help=await vscode.commands.executeCommand("vscode.executeSignatureHelpProvider",document.uri,pos);
      assert(help?.signatures?.[0]?.label.includes("ApiRequest"));
      assert.equal(help.signatures[0].parameters.length,3);
    });
    await check("English return and aliases", async () => {
      const names = (
        await completions(
          document,
          "import [#file as files, #csv como tabela]\nfiles.",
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
    await check("removed modules are not suggested", async () => {
      const names = (await completions(document, "import #")).map(label);
      assert(names.includes("#audio") && !names.includes("#image"));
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
    await check("local time fields PT/EN and native hr constant", async () => {
      const portuguese = (await completions(document, 'va data=tempo.agora()\ndata.')).map(label);
      assert(portuguese.includes("hora") && !portuguese.includes("hour"));
      const english = (await completions(document, 'va date=time.now()\ndate.')).map(label);
      assert(english.includes("hour") && !english.includes("hora"));
      const hour = (await completions(document, 'tempo.agora(h')).find(item => label(item) === "hr");
      assert(hour && hour.kind === vscode.CompletionItemKind.Constant);
    });
    await check("chat result offers real String operations", async () => {
      const names = (await completions(document, 'va name=chat("Nome: ")\nname.')).map(label);
      assert(names.includes("upper"));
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
    await check("Calc V2 namespaces, precision hover and optional derivative order", async () => {
      const names=(await completions(document,"import #calc\ncalc.algebraLinear.")).map(label);
      for(const name of ["resolver","posto","qr","cholesky"])assert(names.includes(name),name);
      const optimization=(await completions(document,"import #calc\ncalc.otimizar.")).map(label);
      assert(optimization.includes("minimo")&&optimization.includes("maximo"));
      const pos=await replace(document,'import #calc\ncalc.derivar("x^4", "x",');
      const help=await vscode.commands.executeCommand("vscode.executeSignatureHelpProvider",document.uri,pos);
      assert(help?.signatures[0]?.label.includes("ordem?"));
      assert.equal(help.activeParameter,2);
      const hovers=await vscode.commands.executeCommand("vscode.executeHoverProvider",document.uri,new vscode.Position(1,7));
      const text=hovers.flatMap(h=>h.contents.map(c=>typeof c==="string"?c:c.value||"")).join("\n");
      for(const value of ["Categoria","Domínio","Precisão","2.0.0-dev","Exemplo"])assert(text.includes(value),value);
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
