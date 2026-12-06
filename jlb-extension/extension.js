const path = require("path");
const vscode = require("vscode");

function range(doc, start, end) {
  return new vscode.Range(doc.positionAt(start), doc.positionAt(end));
}

function contextAt(doc, pos, manifest) {
  const offset = doc.offsetAt(pos);
  const tokens = manifest.tokenize(doc.getText().slice(0, offset));
  const last = tokens.at(-1);
  if (last?.kind === "comment" && last.end === offset) return {};
  const imports = tokens.findIndex(token => token.value === "imports");
  const open = imports >= 0 && tokens[imports + 1]?.value === "{";
  const inImports = open && !tokens.slice(imports + 2).some(token => token.value === "}");
  const inSources = tokens.some(token => token.value === "JLScript") &&
    tokens.some(token => token.value === "src") && tokens.some(token => token.value === "=");
  const before = tokens.at(-2);
  if (last?.kind === "string" && !last.closed) {
    if (before?.value === ":") return {};
    const extension = inImports ? ".jlb" : inSources ? ".jls" : null;
    return extension ? { extension, start: last.offset + 1, prefix: last.literal } : {};
  }
  const prefix = doc.lineAt(pos.line).text.slice(0, pos.character);
  const module = inImports && prefix.match(/#([A-Za-z_]\w*)?$/);
  if (module) return { module: module[1] || "", start: offset - module[0].length };
  if (inImports || inSources) return {};
  return { snippet: open ? "JLScript" : "imports", start: offset - (prefix.match(/\w*$/)?.[0].length || 0) };
}

async function activate(context) {
  const core = await vscode.extensions.getExtension("eohlczin.jlscripter").activate();
  const { manifest } = core;
  const selector = { language: "jlb" };
  const diagnostics = vscode.languages.createDiagnosticCollection("jlb");
  const add = disposable => context.subscriptions.push(disposable);
  add(diagnostics);

  add(vscode.languages.registerCompletionItemProvider(selector, {
    async provideCompletionItems(doc, pos, token) {
      const at = contextAt(doc, pos, manifest);
      const offset = doc.offsetAt(pos);
      if (at.module !== undefined) {
        return manifest.listModules().filter(name => name.startsWith(at.module)).map(name => {
          const item = new vscode.CompletionItem("#" + name, vscode.CompletionItemKind.Module);
          item.range = range(doc, at.start, offset);
          item.documentation = manifest.getModule(name)?.documentation;
          return item;
        });
      }
      if (at.extension && doc.uri.scheme === "file") {
        const base = path.dirname(doc.uri.fsPath);
        const workspace = vscode.workspace.getWorkspaceFolder(doc.uri);
        const candidates = await vscode.workspace.findFiles(
          new vscode.RelativePattern(workspace?.uri || vscode.Uri.file(base), "**/*" + at.extension),
          "**/{node_modules,dist,build,.git}/**", 500, token,
        );
        return candidates.filter(uri => uri.fsPath !== doc.uri.fsPath).flatMap(uri => {
          const relative = path.relative(base, uri.fsPath).split(path.sep).join("/");
          if (path.isAbsolute(relative) || !relative.startsWith(at.prefix)) return [];
          const item = new vscode.CompletionItem(relative, vscode.CompletionItemKind.File);
          item.range = range(doc, at.start, offset);
          return [item];
        });
      }
      if (!at.snippet) return [];
      const item = new vscode.CompletionItem(at.snippet, vscode.CompletionItemKind.Snippet);
      item.range = range(doc, at.start, offset);
      item.insertText = new vscode.SnippetString(at.snippet === "imports"
        ? "imports {\n\t#${1:ui}\n}\n${0}"
        : "JLScript(src=\"${1:main.jls}\");");
      return [item];
    },
  }, "#", "'", '"', "/"));

  const entryAt = (doc, pos) => {
    const { bindings, sources, manifests } = manifest.inspect(doc.getText());
    const offset = doc.offsetAt(pos);
    const includes = entry => entry.offset <= offset && offset < entry.end;
    const source = sources.find(includes);
    const include = manifests.find(includes);
    return {
      binding: bindings.find(entry => includes(entry.token)),
      entry: source || include,
      extension: source ? ".jls" : ".jlb",
    };
  };

  add(vscode.languages.registerHoverProvider(selector, { provideHover(doc, pos) {
    const { binding } = entryAt(doc, pos);
    const library = manifest.getModule(binding?.module);
    if (!binding || !library) return;
    const hover = new vscode.MarkdownString();
    hover.appendCodeblock("#" + binding.module + (binding.alias !== binding.module ? ' : "' + binding.alias + '"' : ""), "jlb");
    hover.appendText(library.documentation || "Biblioteca oficial JLScript.");
    return new vscode.Hover(hover, range(doc, binding.token.offset, binding.token.end));
  } }));

  add(vscode.languages.registerDefinitionProvider(selector, { provideDefinition(doc, pos) {
    if (doc.uri.scheme !== "file") return;
    const { entry, extension } = entryAt(doc, pos);
    const file = entry && manifest.resolveFile(doc.uri.fsPath, entry.literal, extension);
    if (file) return new vscode.Location(vscode.Uri.file(file), new vscode.Position(0, 0));
  } }));

  add(vscode.languages.registerDocumentFormattingEditProvider(selector, { provideDocumentFormattingEdits(doc, options) {
    const original = doc.getText();
    const parsed = manifest.parse(original);
    if (!parsed) return [];
    const eol = doc.eol === vscode.EndOfLine.CRLF ? "\r\n" : "\n";
    const indent = options.insertSpaces ? " ".repeat(options.tabSize) : "\t";
    const lines = original.split(/\r?\n/);
    const tokens = manifest.tokenize(original);
    for (const token of tokens) {
      if (token.kind === "string" && token.value.includes("\n")) return [];
    }
    const first = new Map();
    for (const token of tokens) if (!first.has(token.line)) first.set(token.line, token);
    let depth = 0;
    const formatted = lines.map((line, index) => {
      const token = first.get(index);
      if (!token || !line.trim()) return line;
      if (token.kind !== "string" && token.value === "}") depth = Math.max(0, depth - 1);
      const result = indent.repeat(depth) + line.trimStart();
      if (token.value === "imports" && !line.includes("}")) depth++;
      return result;
    }).join(eol);
    return formatted === original ? [] : [vscode.TextEdit.replace(range(doc, 0, original.length), formatted)];
  } }));

  function validate(doc) {
    if (doc.languageId !== "jlb") return;
    const parsed = manifest.inspect(doc.getText());
    const problems = [...parsed.problems];
    if (doc.uri.scheme === "file") {
      for (const [entries, extension] of [[parsed.sources, ".jls"], [parsed.manifests, ".jlb"]]) {
        for (const entry of entries)
          if (!manifest.resolveFile(doc.uri.fsPath, entry.literal, extension))
            problems.push({ ...entry, message: "Arquivo relativo inválido ou ausente: " + entry.literal });
      }
      if (!doc.isDirty && !problems.length && parsed.manifests.length &&
          !manifest.checkIncludes(doc.uri.fsPath, manifest.parse(doc.getText()))) {
        const entry = parsed.manifests[0];
        problems.push({ ...entry, message: "O encadeamento de manifestos contém um ciclo, um alias em conflito ou um manifesto inválido." });
      }
    }
    diagnostics.set(doc.uri, problems.map(problem => {
      const item = new vscode.Diagnostic(range(doc, problem.offset, problem.end), problem.message);
      item.source = "JLB";
      return item;
    }));
  }
  add(vscode.workspace.onDidOpenTextDocument(validate));
  add(vscode.workspace.onDidSaveTextDocument(validate));
  add(vscode.workspace.onDidChangeTextDocument(({ document }) => validate(document)));
  add(vscode.workspace.onDidCloseTextDocument(doc => diagnostics.delete(doc.uri)));
  vscode.workspace.textDocuments.forEach(validate);

  add(vscode.commands.registerCommand("jlb.run", async () => {
    const doc = vscode.window.activeTextEditor?.document;
    if (!doc || doc.languageId !== "jlb" || doc.uri.scheme !== "file" || !core.trustedWorkspace()) return;
    if (doc.isDirty && !await doc.save()) return;
    const parsed = manifest.parse(doc.getText());
    if (!parsed || parsed.sources.length !== 1) {
      vscode.window.showErrorMessage("Para executar um .jlb, declare exatamente um src em um manifesto válido.");
      return;
    }
    try {
      return await core.runManifest(doc);
    } catch (error) {
      vscode.window.showErrorMessage(error.message);
    }
  }));
}

module.exports = { activate };

