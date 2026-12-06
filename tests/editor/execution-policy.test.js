const assert = require("assert");
const path = require("path");
const { selectExecution } = require("../../vscode-extension/execution/execution-policy");

const filename = path.resolve(__dirname, "fixtures/smart-main.jls");
const document = (source) => ({ fileName: filename, getText: () => source });
async function mode(source, expected, options) {
  const decision = await selectExecution(document(source), options);
  assert.equal(decision.mode, expected, source);
  return decision;
}

async function main() {
  await mode('mostrar("Olá")\nfunc soma(a,b) { return a + b }\nmostrar(soma(10,10))', "output");
  await mode('import [#file, #csv, #database, #api, #net]\nmostrar("ok")', "output");
  await mode('// chat("fake")\n/* import #cli */\nmostrar("import #process; limpar()")', "output");
  await mode('va chat = func(x) { return x }\nmostrar(chat("oi"))', "output");
  await mode('func ler(x) { return x }\nmostrar(ler("oi"))', "output");
  await mode('va obj = {chat: func() { return "oi" }}\nobj.chat()', "output");
  for (const name of ["chat", "ler", "senha", "pausar", "confirmar", "confirm", "limpar", "titulo", "criarApi"])
    await mode(`${name}("teste")`, "terminal");
  for (const source of ['import #cli', 'import [#file, #cli as c]', 'import #process como proc',
    'import [#ui, #style]', 'import #ui as interface', 'import #style como estilo'])
    await mode(source, "terminal");
  for (const name of ["servidor", "server", "criarApi", "criarServidor", "criar", "create", "createServer"])
    await mode(`import #api como web\nva app = web.${name}()`, "terminal");
  await mode('import #api as web\nfunc exemplo(web) { web.server() }', "output");
  await mode('import #net as rede\nrede.tcp.server(9000)', "terminal");
  await mode('import #net\nnet.dns("localhost")', "output");
  await mode('import #whatsapp\nwhatsapp.abrirConversa("5511999999999", "Oi")', "output");
  await mode('import #whatsapp as zap\nva client=zap.client({})', "terminal");
  await mode('import #whatsapp as zap\nfunc exemplo(zap) { zap.client({}) }', "output");
  await mode('import terceiro', "terminal");

  const a = path.resolve(path.dirname(filename), "a.jls");
  const b = path.resolve(path.dirname(filename), "nested", "b.jls");
  const sources = new Map([[a, 'import "nested/b.jls"'], [b, 'import #cli as c']]);
  const decision = await mode('import "a.jls"', "terminal", { readSource: async (file) => sources.get(file) });
  assert.equal(decision.file, b, "nested dependency must be resolved relative to its own file");
  sources.set(b, 'import [#ui as interface, #style como estilo]');
  await mode('import "a.jls"', "terminal", { readSource: async (file) => sources.get(file) });
  sources.set(b, 'mostrar("sem entrada")');
  await mode('import "a.jls"', "output", { readSource: async (file) => sources.get(file) });
  sources.set(b, 'import "../a.jls"');
  await mode('import "a.jls"', "output", { readSource: async (file) => sources.get(file) });
  await mode('import "ausente.jls"', "terminal", { readSource: async () => { throw new Error("ENOENT"); } });
  await mode('import "a.jls"', "terminal", { maxFiles: 1 });
  await mode('mostrar("fonte grande")', "terminal", { maxBytes: 5 });
  console.log("execution-policy: inputs, libraries, servers, aliases, shadows, comments, recursive imports, cycles and bounds PASS");
}
main().catch((error) => { console.error(error); process.exitCode = 1; });
