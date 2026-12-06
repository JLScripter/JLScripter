// The transpiler accepts a deliberately smaller UI than the native runtime.
module.exports = (read, windowType) => {
  const generator = read("application/cli/wasm_ui_generator.hpp");
  const runtime = read("application/cli/wasm_ui_runtime.hpp");
  const children = {};
  const requestOptions = ["method", "headers", "body", "timeout"];
  for (const key of requestOptions)
    if (!runtime.includes("config." + key) && !runtime.includes(`config, "${key}"`))
      throw new Error(`A opção WASM request.${key} mudou no runtime.`);
  const methods = runtime.match(/\[(?:"[A-Z]+"(?:,\s*)?)+\]\.includes\(method\)/)?.[0]?.match(/[A-Z]+/g);
  if (!methods) throw new Error("A lista de métodos HTTP WASM mudou no runtime.");

  const add = (name, returnType, documentation, parameters) => {
    const arity = parameters.length;
    if (!generator.includes(`name=="${name}"&&a.size()==${arity}`) &&
        !generator.includes(`||name=="${name}")&&a.size()==${arity}`))
      throw new Error(`A assinatura WASM de UIWindow.${name} mudou no transpiler.`);
    children[name] = { kind: "method", returnType, signatureKnown: true, minArgs: arity, maxArgs: arity,
      compatibility: "WASM no navegador", documentation,
      parameters: parameters.map(([name, type]) => ({ name, type })) };
  };
  add("uiAppend", "null", "Acrescenta uma árvore declarativa à página existente.", [["elementos", "UIElement"]]);
  add("store", "null", "Salva um valor JSON no armazenamento local da aplicação.", [["chave", "string"], ["valor", "any"]]);
  add("load", "any", "Lê o valor salvo. Retorna nulo se a chave não existir.", [["chave", "string"]]);
  add("removeStore", "null", "Remove a chave do armazenamento local.", [["chave", "string"]]);
  add("route", "null", "Associa um caminho iniciado por / ao ID de um elemento existente na página.", [["caminho", "string"], ["id", "string"]]);
  add("navigate", "null", "Ativa uma rota registrada e atualiza o fragmento da URL.", [["caminho", "string"]]);
  add("fetch", "null", "Executa GET assíncrono. O callback de sucesso recebe JSON ou nulo e o de falha recebe uma mensagem.",
    [["url", "string"], ["sucesso", "function"], ["falha", "function"]]);
  add("request", "null",
    "Executa HTTP assíncrono. Aceita " + methods.map(method => "`" + method + "`").join(", ") +
    ". Opções: `method`, `headers`, `body` JSON e `timeout` em ms. Para autenticação explícita, use o cabeçalho Authorization. Cookies e redirecionamentos são desabilitados pelo runtime. O callback de sucesso recebe JSON ou nulo e o de falha recebe uma mensagem.",
    [["url", "string"], ["opcoes", "object"], ["sucesso", "function"], ["falha", "function"]]);
  for (const name of ["ui", "style", "wind"])
    children[name] = {
      ...windowType.children[name],
      compatibility: name === "style" ? "Nativo e WASM. WASM aceita um subconjunto de estilo." : "Nativo e WASM",
    };
  return { windowMembers: children };
};
