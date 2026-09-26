const vscode = require("vscode");
const symbols = require("./parser");
const api = require("./api-tree");

const KEYWORDS = {
  pt: [
    "va",
    "ins",
    "func",
    "se",
    "senao",
    "escolha",
    "caso",
    "padrao",
    "enquanto",
    "para",
    "retorne",
    "pare",
    "continuar",
    "import",
    "como",
  ],
  en: [
    "let",
    "func",
    "if",
    "else",
    "switch",
    "case",
    "default",
    "while",
    "for",
    "return",
    "break",
    "continue",
    "import",
    "como",
  ],
};

function language(text) {
  return /\b(?:mostrar|se|senao|enquanto|para|retorne)\b/.test(
    text,
  )
    ? "pt"
    : "en";
}
function completion(label, kind, detail, snippet, documentation) {
  const item = new vscode.CompletionItem(label, kind);
  item.detail = detail;
  item.sortText = `${String(kind).padStart(2, "0")}_${label}`;
  if (snippet) item.insertText = new vscode.SnippetString(snippet);
  if (documentation)
    item.documentation = new vscode.MarkdownString(documentation);
  return item;
}
function inCommentOrString(line) {
  if (/\/\//.test(line) || /\/\*/.test(line)) return true;
  let quote = "";
  for (let index = 0; index < line.length; index += 1) {
    if (line[index] === "\\") {
      index += 1;
      continue;
    }
    if (!quote && ["'", '"', "`"].includes(line[index])) quote = line[index];
    else if (quote === line[index]) quote = "";
  }
  return Boolean(quote);
}
function chainNode(before) {
  const match = before.match(/\b([A-Za-z_]\w*(?:\.[A-Za-z_]\w*)*)\.\s*\w*$/);
  if (!match) return null;
  let node = api.roots;
  for (const part of match[1].split(".")) {
    node = node[part]?.children || node[part];
    if (!node) return null;
  }
  return node;
}
function nodeItems(node) {
  return Object.entries(node)
    .filter(([key]) => !["kind", "children"].includes(key))
    .map(([name, value]) =>
      completion(
        name,
        value.kind === "method"
          ? vscode.CompletionItemKind.Method
          : vscode.CompletionItemKind.Module,
        value.kind === "method"
          ? "Método oficial JLScript"
          : "Módulo oficial JLScript",
        value.kind === "method" ? `${name}($0)` : null,
      ),
    );
}

module.exports = {
  provideCompletionItems(document, position) {
    const before = document
      .lineAt(position.line)
      .text.slice(0, position.character);
    const allBefore = document.getText(
      new vscode.Range(new vscode.Position(0, 0), position),
    );
    if (inCommentOrString(before)) return [];
    const locale = language(allBefore);
    const model = symbols.analyze(document);
    const visible = symbols.visibleSymbols(document, position);

    if (/\bimport\s*(?:\[\s*)?#\w*$/i.test(before))
      return api.imports.map((name) =>
        completion(
          `#${name}`,
          vscode.CompletionItemKind.Module,
          "📦 Biblioteca oficial",
          `#${name}`,
          `### #${name}\nBiblioteca oficial da JLScript.`,
        ),
      );
    const node = chainNode(before);
    if (node) return nodeItems(node.children || node);
    const member = before.match(/\b([A-Za-z_]\w*)\.\s*\w*$/);
    if (member) {
      const properties = model.objects.get(member[1]);
      if (properties)
        return properties.map((name) =>
          completion(
            name,
            vscode.CompletionItemKind.Property,
            "Propriedade do objeto",
          ),
        );
      return [];
    }
    if (/\b(?:if|se)\w*$/.test(before))
      return [
        completion(
          locale === "pt" ? "se" : "if",
          vscode.CompletionItemKind.Snippet,
          "Condicional",
          locale === "pt"
            ? "se(\${1:condicao}){\n\t\$0\n}"
            : "if(\${1:condition}){\n\t\$0\n}",
        ),
      ];
    if (/\b(?:for|para)\w*$/.test(before))
      return [
        completion(
          locale === "pt" ? "para" : "for",
          vscode.CompletionItemKind.Snippet,
          "Laço",
          `${locale === "pt" ? "para(va" : "for(let"} \${1:i} = 0; \${1:i} < \${2:10}; \${1:i}++){\n\t\$0\n}`,
        ),
      ];
    if (/\b(?:va|let|ins)\w*$/.test(before))
      return [
        completion(
          locale === "pt" ? "va" : "let",
          vscode.CompletionItemKind.Keyword,
          "Variável",
          `${locale === "pt" ? "va" : "let"} \${1:nome} = \${2:valor}`,
        ),
      ];
    if (/[=(,]\s*\w*$/.test(before))
      return [
        ...visible.map((value) =>
          completion(
            value.name,
            value.constant
              ? vscode.CompletionItemKind.Constant
              : vscode.CompletionItemKind.Variable,
            "Símbolo visível",
          ),
        ),
        ...model.functions.map((fn) =>
          completion(
            fn.name,
            vscode.CompletionItemKind.Function,
            "Função local",
            `${fn.name}($0)`,
          ),
        ),
      ];
    return [
      ...KEYWORDS[locale].map((name) =>
        completion(
          name,
          vscode.CompletionItemKind.Keyword,
          "Palavra-chave JLScript",
        ),
      ),
      ...model.functions.map((fn) =>
        completion(
          fn.name,
          vscode.CompletionItemKind.Function,
          "Função local",
          `${fn.name}($0)`,
        ),
      ),
    ];
  },
};
