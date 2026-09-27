const methods = (names) =>
  Object.fromEntries(names.map((name) => [name, { kind: "method" }]));

const mathMethods = [
  "subtrair", "multiplicar", "raiz", "raizCubica", "absoluto", "arredondar",
  "teto", "piso", "truncar", "seno", "cosseno", "tangente", "aseno",
  "acosseno", "atangente", "log", "log10", "exp", "media", "mediana",
  "moda", "maximo", "minimo", "variancia", "desvioPadrao", "somaLista",
  "produtoLista", "vetor", "formatar", "exibir", "normalizar", "somar",
  "produtoEscalar", "produtoVetorial", "distancia", "matriz", "transposta",
  "determinante", "identidade", "inversa", "aleatorio", "inteiro", "decimal",
  "booleano", "radianos", "graus",
];

module.exports = {
  imports: [
    "api", "math", "json", "system", "watch", "whatsapp", "connector", "mobile",
    "file", "database", "crypto", "process", "env", "net", "thread", "test",
    "log", "compress", "csv", "xml", "cli", "email", "image", "audio", "style", "ui",
    "compiler", "compilador",
  ],
  roots: {
    api: { kind: "module", children: methods([
      "criar", "create", "criarApi", "criarServidor", "servidor", "server", "api", "consultar", "obter",
      "requisitar", "enviar", "enviarJson", "atualizar", "modificar", "remover",
    ]) },
    math: { kind: "module", children: { PI: { kind: "constant" }, E: { kind: "constant" }, ...methods(mathMethods) } },
    json: { kind: "module", children: methods(["parsear", "parse", "stringificar", "stringify", "validar"]) },
    system: { kind: "module" },
    watch: { kind: "module", children: methods(["site", "api"]) },
    whatsapp: { kind: "module", children: methods([
      "criar", "create", "configurar", "configure", "adicionar", "add",
      "selecionar", "select", "listar", "list", "atual", "current",
      "remover", "remove", "conectar", "connect",
    ]) },
    connector: {
      kind: "module",
      children: {
        usb: { kind: "method", children: methods(["listar", "list"]) },
        ip: { kind: "method", children: methods(["parear", "pair"]) },
        adb: { kind: "method" },
        adbPair: { kind: "method" },
        adbDevices: { kind: "method" },
        bluetooth: { kind: "method", children: methods(["listar", "list"]) },
      },
    },
    mobile: { kind: "module", children: methods(["conectar", "connect"]) },
    file: { kind: "module", children: {
      ...methods(["ler", "escrever", "adicionar", "existe", "copiar", "mover", "excluir", "tamanho", "info"]),
      pasta: { kind: "module", children: methods(["criar", "listar", "excluir", "existe", "copiar", "mover"]) },
    } },
    database: { kind: "module", children: methods(["sqlite"]) },
    crypto: { kind: "module", children: {
      ...methods(["sha1", "sha256", "sha512", "uuid", "random"]),
      base64: { kind: "module", children: methods(["codificar", "decodificar"]) },
      hmac: { kind: "module", children: methods(["sha256"]) },
      aes: { kind: "module", children: methods(["chave", "criptografar", "descriptografar"]) },
    } },
    process: { kind: "module", children: methods(["executar", "iniciar", "listar", "existe"]) },
    env: { kind: "module", children: methods(["get", "tem", "set", "remover", "carregar"]) },
    net: { kind: "module", children: {
      ...methods(["dns", "ping", "hostname", "ipLocal"]),
      tcp: { kind: "module", children: methods(["conectar", "servidor"]) },
      udp: { kind: "module", children: methods(["criar"]) },
    } },
    thread: { kind: "module", children: methods(["criar", "executar"]) },
    test: { kind: "module", children: methods(["igual", "diferente", "verdadeiro", "falso", "maior", "menor", "nulo", "naoNulo", "contem", "erro"]) },
    log: { kind: "module", children: methods(["debug", "info", "aviso", "erro", "arquivo", "nivel", "formato"]) },
    compress: { kind: "module", children: methods(["criar", "extrair", "listar", "gzip", "gunzip"]) },
    csv: { kind: "module", children: methods(["ler", "escrever"]) },
    xml: { kind: "module", children: methods(["ler", "parse", "criar", "salvar"]) },
    cli: { kind: "module", children: methods(["criar"]) },
    email: { kind: "module", children: methods(["smtp"]) },
    image: { kind: "module", children: methods(["abrir"]) },
    audio: { kind: "module", children: methods(["abrir", "open"]) },
    style: { kind: "module", children: methods(["criar", "create", "juntar", "merge", "tema", "theme", "class", "classe", "type", "tipo", "id"]) },
    ui: { kind: "module", children: methods(["janela", "window"]) },
    compiler: { kind: "module", children: methods(["create", "language", "tokenize", "featureStatus"]) },
    compilador: { kind: "module", children: methods(["criar", "linguagem", "tokenize", "featureStatus"]) },
    tempo: { kind: "module", children: methods(["agora", "depois", "cada"]) },
    time: { kind: "module", children: methods(["now", "after", "every"]) },
  },
};
