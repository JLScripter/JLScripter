# JLScript — O Guia Completo

**Autor:** Lucas Aguiel Santos de Oliveira
**Dezembro de 2026 • Versão 4.2.0 • Arquitetura V3 • Edição ampliada com GitHub**

> Imagine. Programe. Transforme.
> JLScripter. O futuro começa com uma linha de código.

- Site oficial: https://jlscripter.netlify.app/
- Wikipedia: https://pt.wikipedia.org/wiki/JLScript
- GitHub: https://github.com/JLScripter/JLScripter
- dev.to: https://dev.to/jlscripter
- Medium: https://medium.com/@lucasaguiel5

Este livro reúne os 5 artigos publicados em dezembro de 2026 no dev.to e no Medium, revisados e organizados como um guia único, ampliado com informações do repositório oficial no GitHub. Recursos em desenvolvimento ou planejamento são indicados como tal — não são promessa de disponibilidade na versão atual.

## Sumário

1. Um novo capítulo para o desenvolvimento
2. Como nasceu o JLScript
3. O significado da marca e da extensão `.jls`
4. Qual é o objetivo do JLScript?
5. JLScript na prática — do primeiro código aos pequenos projetos
6. Sintaxe essencial
7. Bibliotecas e ecossistema JLScripter
8. Arquitetura do código-fonte
9. Universal Build Engine, DISC e DIST
10. O futuro do JLScript

## 1. Um novo capítulo para o desenvolvimento

O JLScript está evoluindo. E essa evolução não é apenas sobre adicionar comandos: é sobre tornar a programação mais clara, aproximar ferramentas que normalmente ficam separadas e criar uma experiência de desenvolvimento com identidade própria.

A linguagem brasileira, desenvolvida no Brasil com núcleo em C++, vem ganhando uma sintaxe cada vez mais expressiva. A proposta é permitir que o desenvolvedor concentre sua atenção na lógica, sem abrir mão de recursos mais avançados.

Variáveis, funções, condições, listas, objetos e interação pelo terminal são parte da base da linguagem. Projetos como calculadoras e sistemas de cadastro já foram executados durante o desenvolvimento.

```jls
func apresentar(nome) {
    retorne "Olá, " + nome + "!";
}

va usuario = chat("Qual é o seu nome? ");
mostrar(apresentar(usuario));
```

A biblioteca `#calc` também já teve uma expressão matemática avaliada em teste: `calc.avaliar("10 + 5 * 3")` — resultado esperado: `25`.

### Pipeline

Uma única etapa pode ficar na mesma linha:

```jls
va nomes = ["Lucas", "Joicy"] >> primeiroOrdem();
```

Com duas ou mais operações, cada etapa ocupa sua própria linha:

```jls
va nomes = ["Lucas", "Joicy"]
    >> primeiroOrdem()
    >> segundaOrdem();
```

## 2. Como nasceu o JLScript

Toda linguagem de programação começa com uma pergunta. No caso do JLScript, a pergunta era: por que não criar uma forma própria de programar, com uma sintaxe que faça sentido para quem está aprendendo e espaço para quem deseja construir projetos mais complexos?

Em 2026, no Brasil, Lucas Aguiel começou a desenvolver o JLScript. O que nasceu como uma ideia de linguagem foi se transformando em um projeto com identidade, ferramentas, bibliotecas e uma visão de longo prazo.

JLScript não é uma combinação aleatória de letras. O **J** representa Joicy, o **L** representa Lucas e **Script** remete ao universo da programação.

JavaScript e Python foram referências importantes na construção da sintaxe. O núcleo passou a ser desenvolvido em C++, uma escolha que oferece controle sobre os componentes internos e espaço para evoluir a execução da linguagem.

```jls
va nome = "JLScript";
mostrar("Olá, " + nome + "!");
```

## 3. O significado da marca e da extensão `.jls`

Uma linguagem de programação não é apenas uma ferramenta. Ela também é um projeto de identidade: um nome, um símbolo, uma forma de escrever e uma experiência que as pessoas aprendem a reconhecer.

O símbolo JL representa Joicy e Lucas. Em versões coloridas, os tons de roxo, azul, vermelho e ciano estão associados à identidade do projeto.

Assim como JavaScript utiliza `.js` e Python utiliza `.py`, o JLScript adota `.jls` para identificar seus arquivos de código-fonte.

```jls
va linguagem = "JLScript";
mostrar("Bem-vindo ao " + linguagem);
```

```powershell
jls run ola.jls
```

Outros arquivos: `.jlb` para manifesto de bibliotecas, `.jlsc` para código compilado, `.jlsp` para projetos.

## 4. Qual é o objetivo do JLScript?

O objetivo do JLScript é construir uma linguagem de programação brasileira que seja acessível para quem está começando e capaz de evoluir junto com os projetos de quem já desenvolve.

1. **Aproximar a programação das pessoas** — palavras em português na sintaxe.
2. **Conectar diferentes áreas em um só ecossistema** — automação, interfaces, APIs, cálculos, IA e multimídia.
3. **Oferecer ferramentas para o desenvolvedor** — JLShall, extensão VS Code, documentação e ajuda contextual.
4. **Construir uma base sólida** — testes, mensagens de erro compreensíveis e compatibilidade.
5. **Valorizar a tecnologia criada no Brasil.**

```jls
va idade = 19;

se (idade >= 18) {
    mostrar("Maior de idade");
} senao {
    mostrar("Menor de idade");
}
```

## 5. JLScript na prática

### Seu primeiro arquivo `.jls`

```jls
mostrar("Olá, mundo!");

va nome = chat("Qual é o seu nome? ");
mostrar("Bem-vindo ao JLScript, " + nome + "!");
```

```powershell
jls run ola.jls
```

### Calculadora de expressões com `#calc`

```jls
import #calc;

va expressao = chat("Digite uma expressão: ");
va resultado = calc.avaliar(expressao);
mostrar(resultado);
```

Com `10 + 5 * 3`, o resultado esperado é `25`.

### Cadastro e média escolar

O cadastro demonstra criação de objetos, funções com retorno e acesso a propriedades. Os dados ficam apenas na memória durante a execução.

A média é `(n1 + n2 + n3) / 3`; com `8`, `7` e `9`, a média esperada é `8`, e o critério de aprovação adotado no exemplo é média igual ou superior a 7.

### Contador interativo

```jls
va limite = int(chat("Contar até: "));
va numero = 1;

enquanto (numero <= limite) {
    mostrar(numero);
    numero = numero + 1;
}
```

## 6. Sintaxe essencial

- Variáveis: `va nome = "Lucas"; va idade = 19; va ativo = true;`
- Funções: `func saudacao(nome) { retorne "Olá, " + nome; }`
- Funções curtas: `va quadrado = (n) -> n * n;`
- Condições: `se / senao`, com marcador opcional `?`
- Repetições: `enquanto`, `repetir`
- Operadores: `>>` pipeline, `<<` extração, `>>>` e `<<<` deslocamentos de bits, `->` funções curtas
- Imports: `import #json`, `import [#ui, #style]`
- Assíncrono: `fluxo func carregar() { va resposta = aguarda api.req({...}); }`

Regra do pipeline: uma única operação pode ficar na mesma linha. Duas ou mais operações devem ficar em linhas separadas, com indentação.

## 7. Bibliotecas e ecossistema JLScripter

Bibliotecas: `#ui` interfaces, `#style` estilização, `#cli` terminais, `#api` APIs e HTTP, `#json` JSON, `#fs` e `#file` arquivos, `#os` sistema operacional, `#net` rede, `#calc` matemática, `#tempo` data e tempo, `#test` testes, `#whatsapp` integrações, `#compiler` construção de linguagens, `#ia` inteligência artificial, `#fl` organização musical, `#audio` processamento de áudio, `#plugins` plugins musicais.

A biblioteca `#ui` permite declarar a estrutura de uma aplicação. `#style` controla a aparência de seus elementos, classes e estados.

```jls
import [#ui, #style]

va app = ui.janela();
va total = 0;

func aumentar() {
    total = total + 1;
    app.texto("total", total);
}
```

## 8. Arquitetura do código-fonte

O núcleo é escrito em C++17. O ecossistema reúne um interpretador, compiladores e geradores de código, bibliotecas nativas, um terminal interativo, um sistema de pacotes e ferramentas de desenvolvimento. A independência de ferramentas externas é uma meta progressiva, não uma característica que se considera concluída por antecipação.

Componentes:

| Componente | Responsabilidade |
|---|---|
| JLScript | Linguagem, semântica e execução de programas |
| JLScripter | Ecossistema e ferramentas de desenvolvimento |
| JLShell | Terminal interativo e comandos de projeto |
| JLS Register | Registro, gerenciamento e distribuição de pacotes |
| JLS AI | Integração com modelos e assistência de programação |
| Universal Build | Seleção e coordenação dos motores de compilação |
| DISC | Empacotamento de aplicativos Windows |
| DIST | Distribuição de aplicações web |
| Extensão VS Code | Sintaxe, edição, diagnósticos, documentação e execução |

### Primeiros passos

```powershell
jls version
jls doctor
jls help
```

```jls
va nome = "JLScript";
mostrar("Olá, " + nome + "!");
```

```powershell
jls run app.jls
jls app.jls
jls repl
```

## 9. Universal Build Engine, DISC e DIST

O Universal Build Engine é o motor universal e inteligente de compilação do JLScript. O objetivo é substituir a dependência do CMake e Ninja no fluxo normal e permitir que o JLScript gerencie sua própria compilação. O Native Build já conseguiu executar compilações incrementais reais do núcleo C++, incluindo linker e arquivamento, sem CMake durante a execução do grafo convertido. A independência completa da geração inicial do grafo ainda é um objetivo.

```powershell
jls run build
jls -r build
jls run build --strict
jls run build --fast-cache
jls run build --parallel 2
```

DISC é a distribuição de aplicativos desktop: executável, runtime, DLLs, ícone, versão, recursos, metadados e instalador. DIST é a distribuição web: HTML, CSS, JavaScript Runtime, WebAssembly, assets, PWA e manifestos. O manifesto `package.json` determina a identidade oficial do aplicativo.

Commits recentes no repositório incluem src v2 (productivity: api/json/ia, imports com alias, build universal/native) e Fase 1 de exemplos (01-ola, 02-variaveis-funcoes, 03-pipeline, 04-app-site).

## 10. O futuro do JLScript

O compromisso é transformar boas ideias em recursos que realmente funcionem: revisar o núcleo, testar comandos, documentar comportamentos e reduzir a distância entre escrever um programa e colocá-lo em execução.

**JLScripter. O futuro começa com uma linha de código.**
