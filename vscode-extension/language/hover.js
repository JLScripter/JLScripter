const vscode=require("vscode");


module.exports={


provideHover(document,position)
{


let palavra =
document.getText(
document.getWordRangeAtPosition(position)
);



const docs={


mostrar:
"Mostra informações no console",


va:
"Cria uma variável",


func:
"Declara uma função nomeada explícita (`func nome() {}`) ou uma função anônima (`func() {}`). A forma nomeada recomendada é `nome() {}`.",


se:
"Estrutura condicional",

api:
"`api(url)` faz uma requisição GET. Para operações assíncronas: `api.post()`, `api.put()`, `api.patch()` e `api.delete()`.",

promess:
"Declara uma função que retorna uma promessa. `await`, `then`, `catch` e `finally` devem ser usados em contexto assíncrono.",

async:
"Cria um bloco assíncrono dentro de uma função. Não pode ser usado no escopo global.",

await:
"Aguarda o resultado de uma promessa dentro de `promess` ou `async { }`.",

then:
"Executa um callback quando uma promessa é concluída.",

catch:
"Trata um erro retornado por uma promessa.",

finally:
"Executa ao final da promessa, com sucesso ou erro.",

require:
"Carrega um arquivo ou uma lista de arquivos locais da JLScript.",

mostrarSucesso:
"Mostra uma mensagem de sucesso no terminal.",

progresso:
"Mostra o progresso atual: `progresso(atual, total)`.",

confirmar:
"Solicita uma confirmação e retorna `true` ou `false`."


};



if(docs[palavra])
{

return new vscode.Hover(
[
docs[palavra]
]
);

}


}

};
