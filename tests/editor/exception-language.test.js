const assert = require("assert");
const parser = require("../../vscode-extension/language/model/parser");
const grammar = require("../../vscode-extension/syntaxes/jls.tmLanguage.json");
const keywords = new RegExp(grammar.repository.keywords.patterns[0].match);
for (const name of [
  "try",
  "catch",
  "finally",
  "tente",
  "capture",
  "finalmente",
])
  assert(keywords.test(name), `Keyword ausente: ${name}`);
const symbols = parser.analyzeText(
  "try {} catch (error) {} tente {} capture (erro) {}",
);
assert(
  !symbols.functions.some((symbol) =>
    ["catch", "capture"].includes(symbol.name),
  ),
);
console.log("exception-language: PT/EN keywords and symbol classification OK");
