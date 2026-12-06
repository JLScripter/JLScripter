const assert = require("assert");
const fs = require("fs");
const path = require("path");
const parser = require("../../vscode-extension/language/model/parser");
const api = require("../../vscode-extension/language/registry/api-tree");
const { styleContextAt, styleProperties } = require("../../vscode-extension/language/context/style-context");

const model = parser.analyzeText(
  "import #style\nva card = style({ largura: 320 })",
);
assert(model.imports.includes("style"));
assert(api.imports.includes("style"));
for (const method of [
  "criar",
  "juntar",
  "tema",
  "merge",
  "theme",
  "class",
  "classe",
  "type",
  "id",
])
  assert(api.roots.style.children[method], `Método #style ausente: ${method}`);

const snippets = JSON.parse(
  fs.readFileSync(path.resolve(__dirname, "../../vscode-extension/snippets/jls.json"), "utf8"),
);
assert(snippets["Estilo estruturado"]);
assert(
  snippets["Estilo estruturado"].body.some((line) => line.includes("style({")),
);
const uiModel = parser.analyzeText(
  "import [#ui, #style]\nva app = ui.janela()",
);
assert(uiModel.imports.includes("ui"));
assert(api.imports.includes("ui"));
assert(api.roots.ui.children.janela);
assert(api.roots.ui.children.window);
assert(
  snippets["Janela UI nativa"].body.some((line) =>
    line.includes("style.class"),
  ),
);
assert(
  snippets["Janela UI nativa"].body.some((line) => line.includes("800px")),
);
assert(
  snippets["Janela UI nativa"].body.some((line) =>
    line.includes(".dispositivo"),
  ),
);
assert(
  snippets["Janela UI nativa"].body.some((line) => line.includes("sistema=")),
);

const terminalStyle = parser.analyzeText(
  'va status = "online"\nstatus.style {\n terminal {\n  ne\n',
);
assert.equal(styleContextAt(terminalStyle, terminalStyle.text.length), "terminal");
assert.deepEqual(styleProperties("terminal", "ne").map((entry) => entry.name), ["negrito"]);
const uiStyle = parser.analyzeText(
  'va status = "online"\nstatus.style {\n ui {\n  wid\n',
);
assert.equal(styleContextAt(uiStyle, uiStyle.text.length), "ui");
assert(styleProperties("ui", "wid").some(entry => entry.name === "width"));
assert(styleProperties("ui", "wid").every(entry => entry.name.startsWith("wid")));
const genericStyle = parser.analyzeText(
  'import #style\nva card = style {\n  cor: #fff\n  ',
);
assert.equal(styleContextAt(genericStyle, genericStyle.text.length), "base");
assert(styleProperties("base", "co").some((entry) => entry.name === "color"));

console.log("style-ui-language: imports, API, snippets e completions contextuais validados");
