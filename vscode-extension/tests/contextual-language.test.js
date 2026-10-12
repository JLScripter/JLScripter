const assert = require("assert");
const Module = require("module");
class Position {
  constructor(line, character) {
    this.line = line;
    this.character = character;
  }
}
class Range {
  constructor(start, end) {
    this.start = start;
    this.end = end;
  }
}
class Item {
  constructor(label, kind) {
    this.label = label;
    this.kind = kind;
  }
}
class Text {
  constructor(value) {
    this.value = value;
  }
}
const vscode = {
  Position,
  Range,
  CompletionItem: Item,
  SnippetString: Text,
  MarkdownString: Text,
  CompletionItemKind: {
    Method: 1,
    Module: 2,
    Property: 3,
    Snippet: 4,
    Keyword: 5,
    Constant: 6,
    Variable: 7,
    Function: 8,
  },
  Hover: class {
    constructor(value) {
      this.contents = value;
    }
  },
  Location: class {
    constructor(uri, range) {
      this.uri = uri;
      this.range = range;
    }
  },
  SignatureInformation: class {
    constructor(label) {
      this.label = label;
    }
  },
  ParameterInformation: Text,
  SignatureHelp: class {},
  Diagnostic: class {
    constructor(range, message) {
      this.range = range;
      this.message = message;
    }
  },
  DiagnosticSeverity: { Error: 0 },
};
const original = Module._load;
Module._load = function (name, ...args) {
  return name === "vscode" ? vscode : original.call(this, name, ...args);
};
const completion = require("../language/providers/completion");
const parser = require("../language/model/parser");
const hover = require("../language/providers/hover");
const diagnostics = require("../language/providers/diagnostics");
const providers = require("../language/providers/local-providers");
Module._load = original;
function document(text, version = 1) {
  const lines = text.split("\n");
  const doc = {
    version,
    uri: { toString: () => "file:///context.jls" },
    offsetAt: (p) =>
      lines.slice(0, p.line).reduce((n, line) => n + line.length + 1, 0) +
      p.character,
    positionAt(offset) {
      const before = text.slice(0, offset).split("\n");
      return new Position(before.length - 1, before.at(-1).length);
    },
    lineAt: (line) => ({ text: lines[line] }),
    getText: (r) =>
      r ? text.slice(doc.offsetAt(r.start), doc.offsetAt(r.end)) : text,
    getWordRangeAtPosition(p) {
      const line = lines[p.line];
      let a = p.character,
        b = a;
      while (a && /\w/.test(line[a - 1])) a--;
      while (b < line.length && /\w/.test(line[b])) b++;
      return a === b
        ? null
        : new Range(new Position(p.line, a), new Position(p.line, b));
    },
  };
  return doc;
}
function items(text, version) {
  const doc = document(text, version);
  return completion.provideCompletionItems(doc, doc.positionAt(text.length));
}
function labels(text, version) {
  return items(text, version).map((i) => i.label);
}
let api = labels("import #api\napi.");
assert(api.includes("servidor"));
for (const invalid of ["adb", "bluetooth", "sqlite", "if"])
  assert(!api.includes(invalid));
let connector = labels("import #connector\nconnector.", 2);
assert(connector.includes("adb"));
assert(!connector.includes("servidor"));
assert(labels("import #api como app\napp.", 3).includes("servidor"));
assert.deepEqual(labels("import #api como app\napi.", 4), []);
assert.deepEqual(labels("api.", 5), []);
assert.deepEqual(labels("import #database\nconnector.", 6), []);
assert(labels("import #", 7).includes("#api"));
assert(labels('va usuario = "Lucas"\nusu', 8).includes("usuario"));
assert(labels("func soma(a, b) { retorne a + b }\nsom", 9).includes("soma"));
assert(
  !labels("func a() { va localA = 1 }\nfunc b() {\n ", 10).includes("localA"),
);
assert(labels("func soma(valor, desconto) {\n ", 11).includes("valor"));
assert(
  items("if", 12)
    .find((i) => i.label === "if")
    .insertText.value.startsWith("if ("),
);
assert(
  items("se", 13)
    .find((i) => i.label === "se")
    .insertText.value.startsWith("se ("),
);
assert(
  diagnostics(
    document("import #api\napi.qualquerCoisaQueNaoExiste()", 14),
  ).some((d) => d.message.includes("não possui membro")),
);
assert.deepEqual(labels("/* import #api */\napi.", 15), []);
assert.deepEqual(labels("import #api\nva api = 1\napi.", 16), []);
assert.deepEqual(labels("// api.", 18), []);
assert.deepEqual(labels("/* api.", 19), []);
assert.deepEqual(labels('va texto = "api.', 20), []);
const text = "func soma(a, b) { retorne a + b }\nsoma(1,";
const doc = document(text, 17),
  pos = doc.positionAt(text.length);
const signature = providers.signature.provideSignatureHelp(doc, pos);
assert.equal(signature.signatures[0].label, "soma(a, b)");
assert.equal(signature.activeParameter, 1);
assert.equal(
  providers.definition.provideDefinition(doc, new Position(1, 2)).range.start
    .line,
  0,
);
assert(
  hover
    .provideHover(doc, new Position(1, 2))
    .contents.value.includes("```jls\nsoma(a, b)\n```"),
);
assert.equal(
  providers.references.provideReferences(doc, new Position(1, 2), {
    includeDeclaration: true,
  }).length,
  2,
);
assert.throws(() =>
  providers.rename.provideRenameEdits(doc, new Position(1, 2), "if"),
);
const grammar = JSON.stringify(require("../syntaxes/jls.tmLanguage.json"));
const snippets = require("../snippets/jls.json");
for (const falseName of [
  "async",
  "await",
  "promess",
  "returne",
  "quebra",
  "tentar",
  "capturar",
]) {
  assert(!grammar.includes(falseName));
  assert(
    !Object.values(snippets).some((s) =>
      new RegExp("\\b" + falseName + "\\b").test(s.body.join("\n")),
    ),
  );
}
parser.clear(doc);
assert.deepEqual(labels("va ", 30), []);
assert.deepEqual(labels("va nom", 31), []);
assert.deepEqual(labels("let name", 32), []);
assert(
  items("va", 33)
    .find((i) => i.label === "va")
    .documentation.value.includes("```jls\nva nome = null\n```"),
);
assert(
  items("if", 34)
    .find((i) => i.label === "if")
    .documentation.value.includes("```jls\nif (true)"),
);
assert(!labels("va nome = ", 35).includes("if"));
assert(labels("va nome = ", 36).includes("null"));
assert(
  labels(
    "va esquerda = 2\nva direita = 1\nva resultado = esquerda-dire",
    37,
  ).includes("direita"),
);
const directDatabase = labels(
  'import #database como db\ndb.sqlite(":memory:").',
  38,
);
assert(directDatabase.includes("executar"));
assert(!directDatabase.includes("if"));
const unknownHover = document("import #api\napi.mostrar()", 39);
assert.equal(hover.provideHover(unknownHover, new Position(1, 5)), null);
const named = document(
  "import #connector\nconnector.adb(port=5555, address=",
  40,
);
assert.equal(
  providers.signature.provideSignatureHelp(
    named,
    named.positionAt(named.getText().length),
  ).activeParameter,
  0,
);
const namedRefs = document(
  "func f(n) { retorne n }\nva n = 1\nf(n=2)\nmostrar(n)",
  41,
);
assert.equal(
  providers.references.provideReferences(namedRefs, new Position(1, 3), {
    includeDeclaration: true,
  }).length,
  2,
);
assert(labels("import #file as files\nfiles.", 42).includes("readBytes"));
assert(labels("import [#file as files, #", 43).includes("#audio"));
assert.deepEqual(labels("import #file as ", 44), ["alias"]);
assert(
  items("func f() {\nret", 45).some(
    (i) => i.label === "return" && i.insertText.value.startsWith("return "),
  ),
);
assert(!labels("ret", 46).includes("return"));
assert(!labels("func f() {\nreturn ", 47).includes("if"));
assert(labels("func f() {\nreturn ", 48).includes("null"));
console.log(
  "contextual-language: 12 required scenarios, cache, scopes, hover, signature, definition and false-syntax regressions PASS",
);
