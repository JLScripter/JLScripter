"use strict";

const assert = require("assert");
const fs = require("fs");
const os = require("os");
const path = require("path");
const { spawnSync } = require("child_process");
const grammar = require("../../vscode-extension/syntaxes/jls.tmLanguage.json");
const configuration = require("../../vscode-extension/language-configuration.json");
const snippets = require("../../vscode-extension/snippets/jls.json");
const registry = require("../../vscode-extension/language/registry/library-registry");
const semantic = require("../../vscode-extension/language/providers/semantic");
const manifest = require("../../vscode-extension/package.json");

// Icons travel inside the VSIX. The help page does not rely on private GitHub images.
const extensionRoot = path.resolve(__dirname, "../../vscode-extension");
assert.equal(manifest.icon, "images/jls-extension-logo.png");
const language = manifest.contributes.languages.find((item) => item.id === "jls");
const iconTheme = require("../../vscode-extension/themes/jls-icons.json");
const jlsIcon = iconTheme.iconDefinitions[iconTheme.fileExtensions.jls].iconPath.replace(/^\.\.\//, "./");
assert.deepEqual(language.icon, { light: jlsIcon, dark: jlsIcon });
for (const asset of [manifest.icon, language.icon.light, language.icon.dark]) {
  const png = fs.readFileSync(path.join(extensionRoot, asset));
  assert.equal(png.subarray(0, 8).toString("hex"), "89504e470d0a1a0a");
  assert(png.readUInt32BE(16) > 0 && png.readUInt32BE(20) > 0);
}
const readme = fs.readFileSync(path.join(extensionRoot, "README.md"), "utf8");
assert(readme.startsWith("# JLScript Language"));
// Validate official local README branding assets.
const imagePaths = [
  ...Array.from(
    readme.matchAll(/!\[[^\]]*\]\(([^)\s]+)\)/g),
    match => match[1]
  ),
  ...Array.from(
    readme.matchAll(/<img\b[^>]*\bsrc\s*=\s*["']([^"']+)["']/gi),
    match => match[1]
  )
];

assert(imagePaths.length > 0, "README branding is missing");

for (const image of imagePaths) {
  assert(!/^[a-z][a-z0-9+.-]*:|^\/|^\\/i.test(image),
    `External image: ${image}`);

  const target = path.resolve(extensionRoot, image);
  const relative = path.relative(extensionRoot, target);

  assert(relative && !relative.startsWith("..") &&
    !path.isAbsolute(relative),
    `Invalid image path: ${image}`);

  assert(fs.existsSync(target),
    `Missing README image: ${image}`);

  assert(fs.statSync(target).isFile(),
    `Invalid README image: ${image}`);
}
assert(manifest.scripts.package.includes("--no-rewrite-relative-links"));
for (const shortcut of ["Ctrl+\\", "Ctrl+Alt+Shift+Enter", "Ctrl+Alt+J", "Ctrl+Shift+P"])
  assert(readme.includes(shortcut), `Atalho ausente do guia: ${shortcut}`);
assert(readme.includes("Output → JLScript"));
assert(readme.includes("JLScript Tools"));
assert(readme.includes("Ctrl+Space"));
assert(readme.includes("Ctrl+Shift+Space"));
assert(!/```(?:scss|java|javascript|swift)\b/.test(readme));

// A minimal VS Code data contract, not a replacement for extension-host tests.
function document(text, version = 1) {
  const lines = text.split(/\r?\n/);
  const offsets = [0];
  for (let i = 0; i < text.length; i++)
    if (text[i] === "\n") offsets.push(i + 1);
  const doc = {
    version,
    uri: { toString: () => `file:///visual-${version}.jls` },
    getText: () => text,
    lineAt: (line) => ({ text: lines[line] }),
    offsetAt: (position) => offsets[position.line] + position.character,
    positionAt(offset) {
      let line = 0;
      while (line + 1 < offsets.length && offsets[line + 1] <= offset) line++;
      return { line, character: offset - offsets[line] };
    },
  };
  return doc;
}
function typed(text, version) {
  return semantic
    .classifyTokens(document(text, version))
    .map((token) => ({ ...token, text: text.slice(token.offset, token.end) }));
}
const code = `import #database como db
ins titulo = "Banco"
func soma(valor, desconto = 0) {
    va total = valor - desconto
    retorne total
}
va banco = db.sqlite(":memory:")
banco.executar("SELECT 1")
mostrar(soma(2, 1))
// nomes falsos api.funcaoInventada()
`;
const tokens = typed(code, 1);
const byName = (name) => tokens.filter((token) => token.text === name);
assert(byName("database").some((token) => token.type === "namespace"));
assert(byName("db").every((token) => token.type === "namespace"));
assert(byName("titulo").every((token) => token.type === "variable"));
assert(byName("titulo").every((token) => !token.modifiers.includes("readonly")));
assert(byName("soma").every((token) => token.type === "function"));
assert(byName("valor").every((token) => token.type === "parameter"));
assert(byName("desconto").every((token) => token.type === "parameter"));
assert(byName("total").every((token) => token.type === "variable"));
assert(byName("executar").some((token) => token.type === "method"));
assert(
  byName("mostrar").some(
    (token) =>
      token.type === "function" && token.modifiers.includes("defaultLibrary"),
  ),
);
assert(
  tokens.some(
    (token) =>
      token.type === "comment" && token.text.includes("funcaoInventada"),
  ),
);
assert(
  tokens.some((token) => token.type === "string" && token.text === '"Banco"'),
);
assert(
  !typed("api.semImport()", 2).some((token) =>
    ["namespace", "method"].includes(token.type),
  ),
);
assert(
  !typed("import #api\napi.inventada()", 3).some(
    (token) => token.text === "inventada",
  ),
);
const shadowed = typed("func mostrar(valor) { retorne valor }\nmostrar(1)", 4);
assert(
  !shadowed
    .filter((token) => token.text === "mostrar")
    .some((token) => token.modifiers.includes("defaultLibrary")),
);
assert(!semantic.TOKEN_TYPES.some((type) => /#[0-9a-f]{6}/i.test(type)));
assert.equal(
  semantic.classifyTokens(document(code, 5), { isCancellationRequested: true }),
  null,
);

class Legend {
  constructor(types, modifiers) {
    this.tokenTypes = types;
    this.tokenModifiers = modifiers;
  }
}
class Builder {
  constructor(legend) {
    this.legend = legend;
    this.tokens = [];
  }
  push(line, character, length, type, modifiers) {
    this.tokens.push({ line, character, length, type, modifiers });
  }
  build() {
    return { data: this.tokens };
  }
}
const vscode = { SemanticTokensLegend: Legend, SemanticTokensBuilder: Builder };
const provider = semantic.createSemanticProvider(vscode);
const multiline = document(
  "/* comentário\r\nlinha 2 */\r\nva texto = `primeira\r\nsegunda`",
  6,
);
const segments = provider.provideDocumentSemanticTokens(multiline).data;
for (const segment of segments) {
  assert(segment.length > 0);
  assert(
    segment.character + segment.length <=
      multiline.lineAt(segment.line).text.length,
  );
  assert(segment.type >= 0 && segment.type < semantic.TOKEN_TYPES.length);
}
assert(segments.some((segment) => segment.line === 1));
assert(segments.some((segment) => segment.line === 3));
assert.equal(
  provider.provideDocumentSemanticTokens(multiline, {
    isCancellationRequested: true,
  }),
  null,
);

// Lexical scopes do not guess imports from bare variable names.
assert.equal(grammar.scopeName, "source.jls");
assert(!grammar.repository.nativeModules);
assert(
  grammar.patterns.findIndex((rule) => rule.include === "#variables") <
    grammar.patterns.findIndex((rule) => rule.include === "#keywords"),
);
const lexicalKeyword = new RegExp(
  grammar.repository.keywords.patterns[0].match,
);
const builtinPattern = new RegExp(
  grammar.repository.functions.patterns[0].match,
);
for (const [name, node] of Object.entries(registry.keywords)) {
  if (["TRUE", "FALSE", "NULL_VALUE"].includes(node.token)) continue;
  const contextual = {
    fluxo: "fluxo func", async: "async func", aguarda: "aguarda req", await: "await req",
    tenta: "tenta {", pegar: "pegar(e)", fim: "fim {", lanca: "lanca erro", throw: "throw error",
  }[name];
  assert(
    lexicalKeyword.test(name) || builtinPattern.test(`${name}(`) ||
      (contextual && grammar.patterns.some(rule => rule.match && new RegExp(rule.match).test(contextual))),
    `Keyword real sem scope: ${name}`,
  );
}
for (const name of registry.builtinNames)
  assert(builtinPattern.test(`${name}(`), `Built-in real sem scope: ${name}`);
const falseSyntax = [
  "promess",
  "then",
  "returne",
  "classe",
  "quebra",
  "require",
  "tentar",
  "capturar",
];
for (const name of falseSyntax) {
  assert(!lexicalKeyword.test(name));
  assert(
    !Object.values(snippets).some((snippet) =>
      new RegExp(`\\b${name}\\b`).test(snippet.body.join("\n")),
    ),
  );
}
const seenPrefixes = new Set();
for (const [name, snippet] of Object.entries(snippets)) {
  for (const prefix of [].concat(snippet.prefix)) {
    assert(!seenPrefixes.has(prefix), `Prefix duplicado: ${prefix}`);
    seenPrefixes.add(prefix);
  }
  if (/import #|import \[#|tempo\./.test(snippet.body.join("\n"))) {
    for (const prefix of [].concat(snippet.prefix))
      assert(/^import(?:-|$)|^jls-/.test(prefix), `${name} polui código comum`);
  }
}
assert(snippets.if.body[0].startsWith("if ("));
assert(snippets.se.body[0].startsWith("se ("));
assert(snippets["if-else"].body.some((line) => line === "} else {"));
assert(snippets["se-senao"].body.some((line) => line === "} senao {"));
assert(
  snippets.switch.body.some(
    (line) => line.includes("case") && line.endsWith("{"),
  ),
);
assert(
  !snippets.switch.body.some((line) =>
    /case.*:/.test(line.replace(/\$\{.*?\}/g, "")),
  ),
);
assert.equal(configuration.comments.lineComment, "//");
assert(
  configuration.autoClosingPairs.some(
    (pair) => pair.open === "`" && pair.close === "`",
  ),
);
assert(configuration.folding && configuration.onEnterRules.length > 0);
for (const source of Object.values(configuration.indentationRules))
  assert.doesNotThrow(() => new RegExp(source));
for (const rule of configuration.onEnterRules)
  assert.doesNotThrow(() => new RegExp(rule.beforeText));

// Expand actual snippet defaults and validate all templates against the actual
// JLScript parser. `lint` parses only: never connects devices, sends requests,
// opens windows/audio, or runs the timer/library effects in these templates.
function expandSnippet(body) {
  const values = new Map();
  return body
    .join("\n")
    .replace(
      /\$\{(\d+)(?::([^}]*?)|\|([^}]*?)\|)?\}|\$(\d+)/g,
      (_, n, value, choices, plain) => {
        const index = n || plain;
        if (value !== undefined) values.set(index, value);
        if (choices !== undefined) values.set(index, choices.split(",")[0]);
        return values.get(index) || "";
      },
    );
}
const executable =
  process.env.JLS_TEST_EXECUTABLE ||
  path.resolve(__dirname, "../../build/jls.exe");
if (fs.existsSync(executable)) {
  const directory = fs.mkdtempSync(
    path.join(os.tmpdir(), "jls-visual-real-parser-"),
  );
  try {
    const examples = [...readme.matchAll(/```jls\r?\n([\s\S]*?)\r?\n```/g)];
    assert(examples.length >= 4, "O guia deve conter os exemplos JLScript completos.");
    for (const [exampleIndex, example] of examples.entries()) {
      const text = example[1];
      const filename = path.join(directory, `readme-${exampleIndex + 1}.jls`);
      fs.writeFileSync(filename, `${text}\n`, "utf8");
      const lint = spawnSync(executable, ["--no-color", "lint", filename], {
        encoding: "utf8", timeout: 10000, windowsHide: true,
      });
      assert.equal(lint.status, 0, `Exemplo do README ${exampleIndex + 1}:\n${text}\n${lint.stdout}\n${lint.stderr}`);
      // These public examples have no network, device or filesystem side effects.
      // Input examples use the real runtime stdin, not a simulated chat response.
      if (/import #/.test(text)) continue;
      const run = spawnSync(executable, ["--no-color", "run", filename], {
        encoding: "utf8", input: "Lucas\n", timeout: 10000, windowsHide: true,
      });
      assert.equal(run.status, 0, `Execução do README ${exampleIndex + 1}:\n${run.stdout}\n${run.stderr}`);
      const lines = run.stdout.trim().split(/\r?\n/);
      if (/(?:para|for) \(/.test(text)) assert.deepEqual(lines, ["0", "1", "2", "3", "4"]);
      if (/(?:soma|add)\(10, 5\)/.test(text)) assert.deepEqual(lines, ["15"]);
      if (/(?:chat|ler)\(/.test(text)) assert(run.stdout.includes("Lucas"));
    }
    console.log(`visual: ${examples.length} README examples checked with real jls.exe; safe examples executed PASS`);
    let index = 0;
    for (const [name, snippet] of Object.entries(snippets)) {
      let text = expandSnippet(snippet.body);
      if (name === "Função anônima") text = `va callback = ${text}`;
      if (["Retornar", "Return"].includes(name))
        text = `func contexto() {\n${text}\n}`;
      if (["continue", "continuar", "pular", "break", "pare", "parar"].includes(snippet.prefix))
        text = `while (false) {\n${text}\n}`;
      const filename = path.join(directory, `${++index}.jls`);
      fs.writeFileSync(filename, `${text}\n`, "utf8");
      const run = spawnSync(executable, ["lint", filename], {
        encoding: "utf8",
        timeout: 10000,
        windowsHide: true,
      });
      assert.equal(
        run.status,
        0,
        `Snippet ${name}:\n${text}\n${run.stdout}\n${run.stderr}\n${run.error || ""}`,
      );
    }
    console.log(
      `visual: ${index} templates checked with real jls.exe lint; grammar/configuration/semantic tokens PASS`,
    );
  } finally {
    // Only the exact directory returned by mkdtemp, never a workspace path.
    fs.rmSync(directory, { recursive: true, force: true });
  }
} else {
  console.log(
    "visual: grammar/configuration/semantic tokens PASS; native lint SKIPPED (set JLS_TEST_EXECUTABLE)",
  );
}
