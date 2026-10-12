const assert = require("assert");
const fs = require("fs");
const path = require("path");
const parser = require("../language/model/parser");
const api = require("../language/registry/api-tree");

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
  fs.readFileSync(path.resolve(__dirname, "../snippets/jls.json"), "utf8"),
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

console.log("style-ui-language: imports, API e snippets validados");
