# JLScript para VS Code

<img src="images/jls-logo.png" alt="Logo oficial JLScript" width="96" />

Escreva, execute e explore programas **JLScript 3.2.0**, em português ou inglês,
sem sair do editor.

## O que a extensão oferece

- Destaque de sintaxe e sugestões conforme o contexto, os imports e o escopo.
- Documentação ao passar o mouse, ajuda de parâmetros, navegação e renomeação.
- Diagnósticos no editor e snippets de funções e bibliotecas oficiais.
- Execução normal, entrada de texto interativa e execução assistida pela JLS AI.

A extensão usa o **runtime JLScript instalado**; ela não instala o compilador
nem transforma o VS Code em um ambiente isolado. Execute somente código confiável.

## Comece aqui

1. Instale o JLScript e confirme no terminal: `jls --version`.
2. Salve um arquivo chamado `ola.jls` com o código abaixo.
3. Clique no primeiro botão **Executar JLS**, no canto superior do editor,
   ou pressione **Ctrl+\**.
4. Veja o resultado em **Output → JLScript**.

```jls
mostrar("Olá, JLScript!")
```

Se o runtime estiver em outra pasta, informe o caminho completo de `jls.exe`
na configuração **JLScript: Compiler Path** (`jlscript.compilerPath`).

## Dois modos de execução

| Ação | Onde aparece | Para que serve |
| --- | --- | --- |
| Executar JLS | Output → JLScript | Executar o arquivo atual e ver sua saída e erros. |
| Executar com JLS AI | Terminal → JLSAI | Executar com assistência e continuar conversando em `jlsai>`. |
| Parar execução JLS | Paleta de comandos | Encerrar a execução normal, inclusive quando espera entrada. |
| Como usar JLScript: guia e atalhos | Prévia deste guia | Consultar exemplos e atalhos. |

Os dois botões aparecem somente em arquivos JLScript. O arquivo é salvo antes
da execução. Uma nova execução normal encerra a anterior para evitar saída de
timers ou servidores antigos. **Parar execução JLS** não fecha o terminal JLSAI;
nele, use **Ctrl+C** para interromper a execução.

## Como digitar uma resposta (`chat` e `ler`)

O painel **Output é somente leitura**. Quando o runtime solicita texto, a
extensão abre uma **caixa de entrada** no topo do VS Code. Digite nela e
pressione **Enter**; **Esc** cancela a entrada e interrompe a execução.

```jls
va nome = chat("Qual é seu nome: ")
mostrar(nome)
mostrar("Bem-vindo, " + nome)
```

`chat` guarda a solicitação sem perguntar imediatamente. O primeiro `mostrar`
(ou `show`) solicita e guarda a resposta; os próximos reutilizam o mesmo texto.
Para receber uma string imediatamente, use `ler`:

```jls
va nome = ler("Qual é seu nome: ")
mostrar(nome)
```

Use **Executar JLS** para esse fluxo no editor. A execução assistida no terminal
usa outro caminho de captura e ainda não oferece esse diálogo de entrada.
No terminal normal, execute `jls ola.jls` e digite diretamente nele.

## Funções e retorno

```jls
func soma(a, b) {
    return a + b
}
mostrar(soma(10, 10))
```

Resultado: `20`. Também é possível escrever `retorne`:

```jls
func somar(a, b) {
    retorne a + b
}
mostrar(somar(10, 10))
```

**Separe argumentos com vírgula.** `soma(10+10)` passa um único argumento,
de valor `20`; o parâmetro `b` continua faltando. Nesse caso, **JL013** indica
um problema na chamada, não no `return`.

## Atalhos

| Atalho | Ação |
| --- | --- |
| Ctrl+\ | Executar JLS |
| Ctrl+Alt+Enter | Executar com JLS AI |
| Ctrl+Alt+Shift+Enter | Parar execução JLS |
| Ctrl+Alt+J | Abrir este guia |
| Ctrl+Space | Abrir sugestões do editor |
| Ctrl+Shift+Space | Mostrar parâmetros da chamada |
| F12 | Ir para a definição |
| F2 | Renomear símbolo |
| Ctrl+Shift+P | Abrir a paleta de comandos |

Os quatro primeiros atalhos são da extensão e ficam ativos apenas em JLScript.
Os demais são atalhos padrão do VS Code e podem ser personalizados em
**Arquivo → Preferências → Atalhos de Teclado**.

## Bibliotecas e IntelliSense

Importe a biblioteca antes de usar seus membros. As sugestões respeitam aliases:

```jls
import #file como arquivo
mostrar(arquivo.existe("ola.jls"))
```

Digite `arquivo.` para consultar os membros disponíveis e passe o mouse sobre
um deles para ver a documentação. Sugestões não substituem a execução real:
serviços externos podem exigir dependências, autenticação ou um dispositivo.

## Problemas comuns

- **Não encontrou `jls.exe`:** confira `jls --version` e `jlscript.compilerPath`.
- **Não consegue escrever no Output:** responda na caixa de entrada. Atualize
  **o runtime e a extensão juntos** e recarregue a janela do editor.
- **JL013:** confira os argumentos obrigatórios e as vírgulas da chamada.
- **Não aparece o botão:** salve como `.jls` e confirme o modo de linguagem JLScript.
- **Arquivo não executa:** salve-o e confira se o workspace é confiável.

No terminal, `jls config` abre as configurações da JLS AI, incluindo idioma,
cache, tema e permissões. Essas permissões não são um sandbox do programa JLS.

## Desenvolvimento da extensão

Na pasta `vscode-extension`, execute `npm run compile`, `npm run lint`,
`npm test` e `npm run package`. O VSIX é criado em `dist/`; empacotar não publica
no Marketplace.

O serviço de linguagem fica em `language/`; a execução e o diálogo de entrada
ficam em `execution/`. O catálogo distribuído é
`generated/library-metadata.json`, gerado de `src/` durante o desenvolvimento.
As versões de `package.json` e `package-lock.json` acompanham
`installer/version.json`.
