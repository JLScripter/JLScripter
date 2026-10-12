const vscode = require("vscode");
const parser = require("../model/parser");
const resolution = require("../model/resolution");
const registry = require("../registry/library-registry");
const templates = require("../../snippets/jls.json");
const { signatureLabel, documentation } = require("./presentation");
const { memberContext } = require("../context/member-context");
const { completionContext } = require("../context/completion-context");
function item(name, node, priority, range, snippet) {
  const kinds = vscode.CompletionItemKind;
  const kind =
    node.kind === "module"
      ? kinds.Module
      : node.kind === "property" || node.kind === "field"
        ? kinds.Property
        : node.kind === "constant"
          ? kinds.Constant
          : node.kind === "method"
            ? kinds.Method
            : node.kind === "function"
              ? kinds.Function
              : node.kind === "keyword"
                ? kinds.Keyword
                : node.kind === "snippet"
                  ? kinds.Snippet
                  : kinds.Variable;
  const result = new vscode.CompletionItem(name, kind);
  result.range = range;
  result.sortText = String(priority).padStart(2, "0") + "_" + name;
  result.detail =
    node.kind === "method" || node.kind === "function"
      ? signatureLabel(name, node)
      : node.type || node.module || node.kind;
  result.labelDetails = {
    description: node.module || (node.kind === "keyword" ? "JLScript" : ""),
  };
  if (node.documentation || node.parameters || snippet)
    result.documentation = new vscode.MarkdownString(
      documentation(name, node, snippet),
    );
  if (snippet) result.insertText = new vscode.SnippetString(snippet);
  else if (["function", "method"].includes(node.kind))
    result.insertText = new vscode.SnippetString(name + "($0)");
  return result;
}
function rangeFor(document, start, end) {
  return new vscode.Range(document.positionAt(start), document.positionAt(end));
}
function keywords() {
  return Array.isArray(registry.keywords)
    ? registry.keywords
    : Object.keys(registry.keywords || {});
}
function templateItems(prefix, range, context) {
  const result = new Map();
  for (const value of Object.values(templates)) {
    const prefixes = Array.isArray(value.prefix)
      ? value.prefix
      : [value.prefix];
    for (const name of prefixes) {
      if (
        !name ||
        (name.startsWith("jls-") && !prefix.startsWith("jls-")) ||
        !name.startsWith(prefix)
      )
        continue;
      if (
        !context.allowsTemplate(name) ||
        (registry.keywords?.[name] &&
          !context.allowsKeyword(registry.keywords[name]))
      )
        continue;
      let body = value.body.join("\n");
      if (context.expression && ["lista", "objeto"].includes(name))
        body = body.replace(/^(?:va|let|ins)\s+\$\{\d+:[^}]+\}\s*=\s*/, "");
      result.set(
        name,
        item(
          name,
          {
            kind: registry.keywords?.[name] ? "keyword" : "snippet",
            documentation: value.description,
          },
          6,
          range,
          body,
        ),
      );
    }
  }
  return result;
}
module.exports = {
  provideCompletionItems(document, position, cancellation) {
    if (
      cancellation?.isCancellationRequested ||
      !parser.isCodeAt(document, position)
    )
      return [];
    const offset = document.offsetAt(position);
    const before = document.getText().slice(0, offset);
    const model = parser.analyze(document);
    let currentWord = before.match(/[A-Za-z_][A-Za-z0-9_-]*$/)?.[0] || "";
    let replace = rangeFor(document, offset - currentWord.length, offset);
    const importing = before.match(
      /\bimport\s*(?:\[\s*)?(?:#[A-Za-z_]\w*(?:\s+(?:como|as)\s+[A-Za-z_]\w*)?\s*,\s*)*#(\w*)$/,
    );
    if (importing) {
      const range = rangeFor(
        document,
        offset - importing[1].length - 1,
        offset,
      );
      return registry.imports
        .filter((name) => name.startsWith(importing[1]))
        .map((name) =>
          item(
            "#" + name,
            {
              kind: "module",
              documentation: registry.roots[name]?.documentation,
            },
            0,
            range,
          ),
        );
    }
    if (/\bimport\s+(?:\[\s*)?#[A-Za-z_]\w*\s+(?:como|as)\s*$/.test(before))
      return [
        item(
          "alias",
          {
            kind: "variable",
            documentation: "Nome local escolhido por você para o módulo.",
          },
          0,
          replace,
          "${1:alias}",
        ),
      ];
    const member = memberContext(model, offset);
    if (member) {
      const node = resolution.member(document, position, member.chain)?.value;
      if (!node?.children) return [];
      const range = rangeFor(document, offset - member.prefix.length, offset);
      return Object.entries(node.children)
        .filter(([name]) => name.startsWith(member.prefix))
        .map(([name, value]) => item(name, value, 0, range));
    }
    if (/\bimport\b[^\n;]*$/.test(before)) return [];
    // After a declaration keyword the next token is a new user-chosen name,
    // not a statement, library API or control-flow keyword.
    if (/(?:^|[\n;{}])\s*(?:va|let|ins|func)\s+[A-Za-z_\w]*$/.test(before))
      return [];
    if (/\b(?:como|as)\s+[A-Za-z_\w]*$/.test(before)) return [];
    const context = completionContext(model, offset, currentWord);
    if (context.expression && currentWord.includes("-")) {
      currentWord = currentWord.match(/[A-Za-z_]\w*$/)?.[0] || "";
      replace = rangeFor(document, offset - currentWord.length, offset);
    }
    const result = new Map();
    const add = (completion) => {
      if (!result.has(completion.label))
        result.set(completion.label, completion);
    };
    for (const symbol of parser.visibleSymbols(document, position))
      if (symbol.name.startsWith(currentWord))
        add(
          item(
            symbol.name,
            { ...symbol, kind: symbol.constant ? "constant" : "variable" },
            symbol.parameter ? 1 : 0,
            replace,
          ),
        );
    for (const symbol of parser.visible(model, offset, "functions"))
      if (symbol.name.startsWith(currentWord))
        add(item(symbol.name, { ...symbol, kind: "function" }, 2, replace));
    for (const symbol of parser.visible(model, offset, "bindings"))
      if (symbol.name.startsWith(currentWord))
        add(
          item(
            symbol.name,
            { kind: "module", module: "#" + symbol.module },
            3,
            replace,
          ),
        );
    for (const [name, value] of Object.entries(registry.builtins || {}))
      if (name.startsWith(currentWord)) add(item(name, value, 4, replace));
    for (const name of registry.globals || [])
      if (name.startsWith(currentWord))
        add(item(name, { kind: "module", module: name }, 4, replace));
    const snippets = templateItems(currentWord, replace, context);
    for (const name of keywords())
      if (
        name.startsWith(currentWord) &&
        context.allowsKeyword(registry.keywords?.[name])
      ) {
        // `func` in an expression denotes an anonymous function, not a named declaration.
        const template =
          context.expression && name === "func"
            ? snippets.get("func-anonima")
            : snippets.get(name);
        if (template && template.label !== name) {
          const anonymous = Object.values(templates).find(
            (value) => value.prefix === "func-anonima",
          );
          add(
            item(
              name,
              { kind: "keyword", documentation: anonymous.description },
              5,
              replace,
              anonymous.body.join("\n"),
            ),
          );
        } else add(template || item(name, { kind: "keyword" }, 5, replace));
      }
    for (const value of snippets.values()) add(value);
    return [...result.values()];
  },
};
