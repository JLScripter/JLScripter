const assert = require("assert");
const fs = require("fs");
const path = require("path");
const parser = require("../../vscode-extension/language/model/parser");

const model = parser.analyzeText(`
soma(a, b) { retorne a + b }
func multiplica(a, b) { retorne a * b }
va callback = func(valor) { mostrar(valor) }
soma(1, 2)
`);

assert.deepEqual(
  model.functions.map((item) => item.name),
  ["soma", "multiplica"],
);
assert.deepEqual(model.functions[0].parameters, ["a", "b"]);
assert.deepEqual(model.functions[1].parameters, ["a", "b"]);

const snippets = JSON.parse(
  fs.readFileSync(path.resolve(__dirname, "../../vscode-extension/snippets/jls.json"), "utf8"),
);
assert(snippets["Função"].body[0].startsWith("${1:nome}"));
assert(snippets["Função explícita"].body[0].startsWith("func "));
assert(snippets["Função anônima"].body[0].startsWith("func("));
assert(snippets["Retornar"].body[0].startsWith("retorne "));
assert(snippets["Return"].body[0].startsWith("return "));
assert.deepEqual(parser.analyzeText('func answer() { return 42 }').functions[0].returnExpressions.map(e => e.kind), ['literal']);
const arrow = parser.analyzeText('va dobro = (n) -> n * 2\nmostrar(dobro(4))');
assert.deepEqual(arrow.variables.find(item => item.name === 'dobro').parameters, ['n']);
assert(arrow.variables.some(item => item.name === 'n' && item.parameter));
assert.deepEqual(require('../../vscode-extension/language/model/tokenizer').tokenize('(x)->x').map(t => t.value), ['(', 'x', ')', '->', 'x']);
assert.deepEqual(require('../../vscode-extension/language/model/tokenizer').tokenize('x <<< 1 >>> 2').map(t => t.value), ['x', '<<<', '1', '>>>', '2']);

console.log("function-language: three function forms and symbols validated");
