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
    this.value = value ?? "";
  }
  appendMarkdown(value) { this.value += value; }
  appendText(value) { this.value += value; }
  appendCodeblock(value, language) { this.value += "\n```" + language + "\n" + value + "\n```\n"; }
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
const completion = require("../../vscode-extension/language/providers/completion");
const parser = require("../../vscode-extension/language/model/parser");
const hover = require("../../vscode-extension/language/providers/hover");
const diagnostics = require("../../vscode-extension/language/providers/diagnostics");
const providers = require("../../vscode-extension/language/providers/local-providers");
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
assert(labels("import #api como app\napi.", 4).includes("get"));
assert(labels("api.", 5).includes("get"));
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
assert(labels("/* import #api */\napi.", 15).includes("get"));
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
const grammar = JSON.stringify(require("../../vscode-extension/syntaxes/jls.tmLanguage.json"));
const snippets = require("../../vscode-extension/snippets/jls.json");
for (const falseName of [
  "promess",
  "returne",
  "quebra",
  "tentar",
  "capturar",
]) {
  assert(!new RegExp("\\b" + falseName + "\\b").test(grammar));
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
const questionDoc = document('if (idade >= 18?) { mostrar("ok") }', 391);
const questionHover = hover.provideHover(questionDoc, new Position(0, 15));
assert(questionHover.contents.value.includes('idade >= 18'));
assert(questionHover.contents.value.includes('não altera o resultado'));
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
assert(labels("import [#file as files, #", 43).includes("#csv"));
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

assert(labels('va nome=" Lucas "\nnome.', 101).includes("aparar"));
assert(labels('va nome=" Lucas "\nnome.', 102).includes("trim"));
assert(labels('va parts="a,b".split(",")\nparts[1].', 103).includes("upper"));
const stringHoverDoc = document('va nome=" Lucas "\nnome.aparar()', 104);
assert(hover.provideHover(stringHoverDoc, new Position(1, 7)).contents.value.includes("Remove whitespace Unicode"));
const stringSignatureDoc = document('va nome="abc"\nnome.fatiar(', 105);
assert(providers.signature.provideSignatureHelp(stringSignatureDoc, stringSignatureDoc.positionAt(stringSignatureDoc.getText().length)).signatures[0].label.includes("inicio"));
assert.deepEqual(labels('va code="""nome.\napi.', 106), []);

// Native files come from the same Core contract table; imports remain scoped.
assert(labels('arquivo.',201).includes('lerLinhas'));
assert(labels('file.',202).includes('readBytes'));
assert(labels('file.read("a.txt").',203).includes('trim'));
assert(labels('file.readLines("a.txt")[1].',204).includes('upper'));
assert(labels('file.info("a.txt").',205).includes('tamanho'));
assert(labels('file.modifiedAt("a.txt").',206).includes('year'));
assert(labels('file.findText("a.txt","a")[1].',207).includes('column'));
assert(labels('import #fs as disk\ndisk.',208).includes('folder'));
assert(labels('import #file as disk\ndisk.readBytes("a").',209).includes('toString'));
assert(!labels('va file = {only:1}\nfile.',210).includes('read'));
const fileImportItems=items('import #f',211);
assert(fileImportItems.find(i=>i.label==='#fs').sortText < fileImportItems.find(i=>i.label==='#file').sortText);
assert(fileImportItems.find(i=>i.label==='#file').detail.includes('DeprecatedModuleWarning'));
console.log('native-files: Core, Strings/Lists/Objects, legacy module, shadowing and deprecated imports PASS');

// Imported APIs are discoverable by method prefix without introducing invalid
// unqualified function calls. Aliases, lexical scope and edits remain authoritative.
assert(labels('import #math como calc\nrai',301).includes('calc.raiz'));
assert(!labels('rai',302).includes('math.raiz'));
assert(!labels('import #json\nrai',303).includes('math.raiz'));
assert(!labels('import #math como calc\nrai',304).includes('math.raiz'));
const qualifiedSqrt=items('import #math as calc\nrai',305).find(i=>i.label==='calc.raiz');
assert(qualifiedSqrt.insertText.value.startsWith('calc.raiz('));
assert(qualifiedSqrt.filterText.startsWith('raiz '));
assert(qualifiedSqrt.detail.endsWith(' · #math'));
assert(labels('import [#math como calc, #json as dados]\npar',306).includes('dados.parsear'));
assert(!labels('func f() { import #math como calc }\nrai',307).includes('calc.raiz'));
assert(!labels('import #math como calc\nva calc = {}\nrai',308).includes('calc.raiz'));
assert(!labels('rai\nimport #math',309).includes('math.raiz'));
assert(labels('import #math as calc\nfunc f() {\nrai',310).includes('calc.raiz'));
assert(!labels('import #math as calc\nva other = {}\nother.rai',311).includes('calc.raiz'));
assert(items('import #math as calc\ncalc.rai',312).find(i=>i.label==='raiz').detail.endsWith(' · #math'));
assert(labels('import #style\ncri',313).includes('style.criar'));
assert(labels('import #ui as tela\njan',314).includes('tela.janela'));
assert(!labels('import #math como calc\n"rai',315).includes('calc.raiz'));
assert(!labels('import #math como calc\n// rai',316).includes('calc.raiz'));
// The same URI changes imports: neither removed aliases nor other documents leak.
assert(labels('import #math as primeiro\nrai',317).includes('primeiro.raiz'));
const changedImports=labels('import #math as segundo\nrai',318);
assert(changedImports.includes('segundo.raiz'));
assert(!changedImports.includes('primeiro.raiz'));
assert(!labels('rai',319).some(name=>name.endsWith('.raiz')));
console.log('import-aware discovery: qualified calls, PT/EN aliases, lexical scope, shadowing, edits and isolation PASS');
assert(labels('va data=tempo.agora()\ndata.',220).includes('hora'));
assert(!labels('va data=tempo.agora()\ndata.',221).includes('hour'));
assert(labels('va date=time.now()\ndate.',222).includes('hour'));
assert(!labels('va date=time.now()\ndate.',223).includes('hora'));
assert.strictEqual(items('tempo.agora(h',224).find(i=>i.label==='hr').kind, vscode.CompletionItemKind.Constant);

for (const keyword of ["va", "let", "ins"]) {
  const declarations = parser.analyzeText(`${keyword} mutable = 1\nmutable = 2`);
  assert.strictEqual(declarations.variables[0].constant, false, `${keyword} is a mutable declaration alias`);
}
const insCompletion = items("ins mutable = 1\nmut", 225).find((entry) => entry.label === "mutable");
assert(insCompletion);
assert.strictEqual(insCompletion.kind, vscode.CompletionItemKind.Variable);
console.log("declaration aliases: va/let/ins stay mutable and completion uses Variable kind PASS");

assert(labels('import #fs\nfs.',401).includes('observar'));
assert(labels('import #cli\ncli.',402).includes('perguntar'));
assert(labels('import #whatsapp\nva zap=whatsapp.cliente({})\nzap.',403).includes('enviarMensagem'));
assert(!labels('va zap={}\nzap.',404).includes('enviarMensagem'));
assert(labels('import #cli\nva app=cli.criar({nome:"app"})\nva cmd=app.comando("x","descrição")\ncmd.',405).includes('opcao'));
assert(labels('import #whatsapp\nva zap=whatsapp.cliente({})\nzap.mensagem(fluxo func(msg){\nmsg.',406).includes('responder'));
assert(labels('import #whatsapp\nva zap=whatsapp.cliente({})\nfluxo func main(){\nva sent=aguarda zap.enviarMensagem("5511999999999","oi")\nsent.',407).includes('id'));
assert(labels('import #fs\nva watcher=fs.observar(".",func(event){})\nwatcher.',408).includes('parar'));
console.log('official contracts: imported local WhatsApp, async messages, typed command and watcher completion PASS');

function acceptAtMarker(marked, label) {
  const offset = marked.indexOf('|');
  const text = marked.replace('|', '');
  const doc = document(text, 500 + offset);
  const selected = completion.provideCompletionItems(doc, doc.positionAt(offset)).find(item => item.label === label);
  assert(selected, label);
  const inserted = typeof selected.insertText === 'string' ? selected.insertText : selected.insertText?.value || selected.label;
  return text.slice(0,doc.offsetAt(selected.range.start)) + inserted.replace(/\$0/g,'') + text.slice(doc.offsetAt(selected.range.end));
}
assert.equal(acceptAtMarker('mos|trar("oi")','mostrar'),'mostrar("oi")');
assert.equal(acceptAtMarker('api.ge|t("https://example.invalid")','get'),'api.get("https://example.invalid")');
assert.equal(acceptAtMarker('import #wh|atsapp','#whatsapp'),'import #whatsapp');
assert.equal(acceptAtMarker('func somar(a,b){retorne a+b}\nso|mar(1,2)','somar'),'func somar(a,b){retorne a+b}\nsomar(1,2)');
assert.equal(acceptAtMarker('mos|','mostrar'),'mostrar()');
const chainedText='import #database\ndatabase.sqlite(":memory:").executar';
const chainedDoc=document(chainedText,600);
assert(hover.provideHover(chainedDoc,chainedDoc.positionAt(chainedText.length-2)).contents.value.includes('executar'));
console.log('completion edits: full identifiers, existing calls, imports and hover on returned objects PASS');

const uiBase = 'import #ui\nva app=ui.janela()\napp.ui({\n';
assert(labels(uiBase + 'bu', 701).includes('button'));
assert(labels(uiBase + 'main {\n sw', 702).includes('switch'));
assert(!labels(uiBase + 'main {\n ', 703).includes('if'));
assert(!labels(uiBase + 'main {\n ', 704).includes('iframe'));
assert(labels(uiBase + 'input(pla', 705).includes('placeholder'));
assert(labels(uiBase + 'input(des', 706).includes('desabilitado'));
assert(!labels(uiBase + 'h1(dis', 707).includes('disabled'));
assert(!labels(uiBase + 'input(id="x", i', 708).includes('id'));
assert.deepEqual(labels(uiBase + 'select {\n ', 709).sort(), ['optgroup', 'option']);
for (const [index, name] of ['switch', 'progress', 'input'].entries())
  assert.deepEqual(labels(uiBase + name + ' {\n ', 730 + index), [], `${name} cannot render child elements`);
assert.deepEqual(labels(uiBase + 'select { optgroup {\n ', 736), ['option']);
assert(items(uiBase + 'sel', 737).find(entry => entry.label === 'select').insertText.value.startsWith('select {'));
assert(items(uiBase + 'select { optg', 738).find(entry => entry.label === 'optgroup').insertText.value.startsWith('optgroup {'));
assert(items(uiBase + 'h1', 739).find(entry => entry.label === 'h1').insertText.value.startsWith('h1('));
assert(items(uiBase + 'but', 740).find(entry => entry.label === 'button').insertText.value.startsWith('button('));
assert(items(uiBase + 'table { tr { td', 741).find(entry => entry.label === 'td').insertText.value.startsWith('td('));
assert(items(uiBase + 'ul { li', 742).find(entry => entry.label === 'li').insertText.value.startsWith('li('));
assert(items(uiBase + 'h1', 743).find(entry => entry.label === 'h1').documentation.value.includes('Aceita elementos filhos'));
assert(items(uiBase + 'but', 744).find(entry => entry.label === 'button').documentation.value.includes('Aceita elementos filhos'));
assert(labels(uiBase + 'h1 {\n ', 745).includes('strong'));
assert.deepEqual(labels(uiBase + 'option {\n ', 746), ['text']);
assert(labels(uiBase + 'button(click=func(){\n mos', 745).includes('mostrar'));
assert(labels('import #ui as tela\nva janela=tela.window()\njanela.', 710).includes('abrir'));
assert(!labels('va button = 1\nbu', 711).includes('btn'));
assert(labels('import [#ui,#style]\nva app=ui.window()\napp.style({ .card {\n borderR', 712).includes('borderRadius'));
assert(labels('import #style as estilo\nva s=estilo({\n padd', 713).includes('padding'));
assert(labels('import #style\nstyle.class("card", {\n minW', 714).includes('minWidth'));
assert(!labels('va text="x"\ntext.style { terminal { wid', 715).includes('width'));
assert(labels('va corEscolhida="red"\nva text="x"\ntext.style { cor: corE', 718).includes('corEscolhida'));
assert(labels(uiBase+'button(id="x"); bu',719).includes('button'));
assert(labels(uiBase+'button(id="x") bu',720).includes('button'));
assert(labels('import #style\n'+uiBase+'button(style=style { cor:"red"\n wid',721).includes('width'));
assert(!labels('import #style as s\nfunc f(s){va x=s({\nwid',722).includes('width'));
assert(!labels('func f(){import #style as s}\nva x=s({\nwid',723).includes('width'));
const styleValueText='va cor="red"\nva txt="x"\ntxt.style { cor: cor }';
const styleValueDoc=document(styleValueText,724);
assert(hover.provideHover(styleValueDoc,styleValueDoc.positionAt(styleValueText.lastIndexOf('cor')+1)).contents.value.includes('Variável local'));
const styleFunctionText='func cor(){retorne "red"}\nva txt="x"\ntxt.style { cor: cor() }';
const styleFunctionDoc=document(styleFunctionText,725);
assert(hover.provideHover(styleFunctionDoc,styleFunctionDoc.positionAt(styleFunctionText.lastIndexOf('cor')+1)).contents.value.includes('Função declarada neste projeto'));
const uiHoverText=uiBase+'button';
const uiHoverDoc=document(uiHoverText,716);
assert(hover.provideHover(uiHoverDoc,uiHoverDoc.positionAt(uiHoverText.length-2)).contents.value.includes('interface'));
const factoryText='import #ui\nui.janela';
const factoryDoc=document(factoryText,717);
assert(hover.provideHover(factoryDoc,factoryDoc.positionAt(factoryText.length-2)).contents.value.includes('Cria uma janela nativa'));
console.log('UI/style: declarative elements, attributes, aliases, child restrictions, window methods and schema properties PASS');

const webWindow = 'import #ui\nva app=ui.window()\napp.';
for (const name of ['backend','motor','update','atualizar','close','fechar','text','texto','value','valor','setAttribute','atributo','get','obter'])
  assert(labels(webWindow, 850).includes(name), `UI V3 window method absent: ${name}`);
const webStyle = 'import [#ui,#style]\nva app=ui.window()\napp.style({\n';
assert.deepEqual(labels(webStyle+'.button:ho',851), ['hover']);
assert(labels(webStyle+'button:fo',852).includes('focus'));
assert(labels(webStyle+'#principal:des',853).includes('desabilitado'));
assert(labels(webStyle+'.button:hover {\n gridAuto',854).includes('gridAutoFlow'));
assert(labels(webStyle+'.button {\n alignC',855).includes('alignContent'));
assert(!labels('va app={}\napp.',856).includes('backend'));
console.log('UI V3: bilingual window state API, schema CSS additions, pseudo-state completions and shadow boundaries PASS');

for (const [index, text, expected] of [
  [0, 'import #connector\nconnector.usb.', ['connect', 'conectar', 'list', 'listar']],
  [1, 'import #connector\nconnector.ip.', ['connect', 'adb', 'pair', 'conectarAdb']],
  [2, 'import #thread\nva task=thread.create(func(){return false})\nva result=task.waitResult()\nresult.', ['completed', 'timeout', 'cancelled', 'value', 'error']],
  [3, 'import #database\nva number=database.int64("9223372036854775807")\nnumber.', ['equals', 'compare', 'toString', 'toNumber']],
]) {
  const actual=labels(text, 900+index);
  for(const name of expected)assert(actual.includes(name), `Part 7/8 completion missing ${name}: ${text}`);
}
console.log('part 7/8: owned connector namespaces, structured task outcomes and exact SQL integers complete through the real editor provider PASS');

// Native Core + Flow uses the existing providers and source-derived contracts.
assert(labels('10 >>',910).includes('somar'));
assert(!labels('10 >>',911).includes('maiusculo'));
assert(!labels('10 >>',912).includes('media'));
assert(labels('"Lucas" >>',913).includes('maiusculo'));
assert(labels('"Lucas" >>',914).includes('limparEspacos'));
assert(!labels('"Lucas" >>',915).includes('raiz'));
assert(labels('[1,2] >>',916).includes('filtrar'));
assert(labels('[1,2] >>',917).includes('somar'));
assert(!labels('va somar=4\n10 >> so',918).includes('somar'));
assert(labels('va dobro=func(x){retorne x*2}\n10 >> do',919).includes('dobro'));
const flowDoc=document('10 >> somar(',920);
assert.equal(providers.signature.provideSignatureHelp(flowDoc,flowDoc.positionAt(flowDoc.getText().length)).activeParameter,1);
const flowHover=document('"x" >> maiusculo',921);
assert(hover.provideHover(flowHover,flowHover.positionAt(12)).contents.value.includes('Pipeline'));
assert(diagnostics(document('10 >> maiusculo()',922)).some(error=>error.code==='flow-type'));
const extractDoc=document('va usuario={nome:"Lucas",idade:19}\nva {  } << usuario',923);
const inside=extractDoc.getText().indexOf('  }')+1;
assert(completion.provideCompletionItems(extractDoc,extractDoc.positionAt(inside)).some(entry=>entry.label==='nome'));
const extractedDoc=document('va usuario={nome:"Lucas",idade:19}\nva { nome,idade } << usuario\nnome.',924);
assert(completion.provideCompletionItems(extractedDoc,extractedDoc.positionAt(extractedDoc.getText().length)).some(entry=>entry.label==='maiusculo'));
assert(labels('import #calc\ncalc.',925).includes('info'));
assert(labels('so',926).includes('somar'));
assert(labels('P',927).includes('PI'));
console.log('Native Core + Flow: typed pipeline completion, shadowing, signature, hover, diagnostics, extract inference and Calc migration PASS');

for(const name of ["substituirEm","splice","atualizarEm","updateAt","removerUltimo","removerPrimeiro","mapearAchatar","flatMap"])assert(labels("va itens=[1,2]\nitens.",1000).includes(name),name);
assert(labels("va itens=[1,2]\nitens >> subst",1001).includes("substituirEm"));
const batchDoc=document("va itens=[1,2]\nitens.substituirEm",1002);
assert(hover.provideHover(batchDoc,batchDoc.positionAt(batchDoc.getText().length-2)).contents.value.includes("removidos"));
const helpDoc=document("va itens=[1,2]\nitens.substituirEm(0,1,",1003);
const batchHelp=providers.signature.provideSignatureHelp(helpDoc,helpDoc.positionAt(helpDoc.getText().length));
assert(batchHelp.signatures[0].label.includes("...valores"));
for(const name of ["media","varianciaAmostral","regressaoLinear"])assert(labels("import #calc\ncalc.estatistica.",1010).includes(name),name);
assert(labels("import #calc\nva e=calc.expressao(\"x+1\")\ne.",1011).includes("variaveis"));
assert(!labels("ava",1012).includes("avaliar"));
console.log("Collections V2 + Calc: completion, hover, signature and expression inference PASS");

for(const [index,name] of ["adicionar","adicionarInicio","remover","removerEm","inserir","substituirEm","atualizarEm","removerTodos"].entries()) {
  const text=`va lista=[1,2,3]\nlista.${name}`;
  const doc=document(text,1100+index);
  const info=hover.provideHover(doc,doc.positionAt(text.length-2)).contents.value;
  for(const section of ["Retorna","Mutação","Exemplo","Possíveis erros"])assert(info.includes(section),`${name}: ${section}`);
}
for(const [index,name,argumentsText,active] of [[0,"adicionar","1,2,3,",1],[1,"remover","1,2,",1],[2,"inserir","0,1,2,",2],[3,"substituirEm","0,1,99,100,",2]]) {
  const text=`va lista=[1,2,3]\nlista.${name}(${argumentsText}`;
  const doc=document(text,1120+index);
  const help=providers.signature.provideSignatureHelp(doc,doc.positionAt(text.length));
  assert(help.signatures[0].label.includes("..."),name);
  assert.equal(help.activeParameter,active,name);
}
const calcOptional=document('import #calc\ncalc.avaliar("2+3",',1140);
const calcSignature=providers.signature.provideSignatureHelp(calcOptional,calcOptional.positionAt(calcOptional.getText().length));
assert(calcSignature.signatures[0].label.includes("variaveis?"));
assert(labels("import #calc\ncalc.",1141).includes("fatorar"));
console.log("Post-implementation audit: variadic signature help, mutation contracts, examples and actual Calc operations PASS");
