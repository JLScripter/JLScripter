# JLScript v4.2.0

**Correcao do nucleo (12/11/2026):** listas e texto agora usam indices base zero
em colchetes, metodos, buscas e callbacks. Programas que usavam a antiga base um
precisam da [migracao documentada](docs/migration/zero-based-indices.md).
[Contratos do nucleo](docs/language/core-semantics.md).

Pacotes/providers: `jls install postgresql`, dependências persistentes e
`database.connect(...)` pela biblioteca oficial. Veja [comandos, arquitetura
e testes reais](docs/PACKAGE_MANAGER.md).
Resultados da integração local: [entrega de 12/10/2026](docs/PACKAGE_MANAGER_DELIVERY_2026-10-12.md).

Linguagem de programação em português, com CLI, interpretador, biblioteca padrão e extensão para VS Code.

## Organização do projeto

O código ativo fica em `src/`, `JLS_AI/`, `libs/`, `vscode-extension/` e `site/`.
Testes ficam em `tests/`, exemplos em `examples/` e ferramentas em `scripts/`.
`build/` é o build CMake; `bin/` reúne o runtime local e suas DLLs. Backups e
builds antigos estão preservados em `archive/`, separados do código ativo.

Veja a árvore, os caminhos atualizados e as regras de manutenção em
[docs/REPOSITORY_LAYOUT.md](docs/REPOSITORY_LAYOUT.md).

```powershell
cmake -S . -B build
cmake --build build --parallel 4
.\build\jls.exe --version
.\build\jls.exe run examples/basics/ola_mundo.jls
```

O CMake gera `build/jls.exe`; `.\build\jls.exe dev build`, executado dentro do
projeto, sincroniza o runtime em `bin/` e a instalação configurada. Para testar
somente o build sem atualizar a instalação, execute diretamente `build/jls.exe`. A compilação direta
com CMake não sincroniza `bin/`: uma cópia antiga nessa pasta pode continuar
executando contratos anteriores. Use `jls dev status` para conferir as cópias e
`jls dev build` como fluxo de atualização do runtime de desenvolvimento.

## Instalação por terminal (canal privado)

PowerShell, Linux glibc x64/ARM64 e Termux ARM64 têm instaladores e pacotes
preparados para Releases privadas no GitHub. Veja os [comandos, pré-requisitos e
estado real de validação](docs/PRIVATE_DISTRIBUTION.md). Os usuários precisam de
acesso ao repositório; nenhum download público ou binário Termux fictício é usado.

## Destaques desta versão

- `api(url)` para consultas GET HTTPS com retorno estruturado;
- `#watch` com consulta de APIs, sites e filtros de conteúdo;
- funções curtas: `soma(a, b) { }`;
- recursos nativos de console, confirmação, progresso e conversões;
- durações e timers nativos com `esperar`, `tempo.agora`, `tempo.depois` e `tempo.cada`;
- conexões autorizadas com Android por USB/IP através de `#connector` e `#mobile`;
- extensão VS Code 4.2.0 com IntelliSense contextual, aliases PT/EN, snippets e diagnósticos;
- `return`/`retorne`, imports `as`/`como` e buffers binários para arquivos e mídia WhatsApp.

`installer/version.json` é a fonte oficial da versão **4.2.0**, build **146**,
canal `stable`. CLI, terminal, recursos PE, extensão e distribuição devem
corresponder a esse registro. [Verificação da release local](docs/RELEASE_3_2_0.md).
A versão não implica que todo o roadmap está
pronto: veja [estado real das funcionalidades](docs/FEATURE_STATUS.md).

## Instalação no Windows

O instalador desta versão é `JLScript-4.2.0-windows-x64-setup.exe` e o pacote
portátil é `JLScript-4.2.0-windows-x64.zip`. A geração local não publica uma
release no GitHub nem equivale a uma assinatura Authenticode. Após instalar:

```powershell
jls version
jls --help
```

Consulte [installer/README.md](installer/README.md) e [CHANGELOG.md](CHANGELOG.md).

## Registry dentro do JLShell

Abra `jls` e, **no prompt `jls>`**, digite `jlsr` ou `jls-registry`:

```text
jls> jlsr
```

O menu abre na mesma janela: ↑/↓ navegam, Enter seleciona, Esc volta e
Q/Ctrl+C fecham o Registry e retornam ao JLShell, preservando suas variáveis.
Comandos como `jlsr login`, `jlsr send "api.jls" --api`, `jlsr ls` e
`jlsr help` também são aceitos diretamente nesse prompt.

O cliente requer Node.js 24+ no PATH. O instalador/portátil inclui somente
`tools/jls-registrer/{cli,shared}`; não instala ou inicia um servidor.
`JLS_REGISTRY_HOME` pode selecionar outra pasta do componente e
`JLS_REGISTRY_NODE` um executável Node específico. Não é necessário `npm link`
para usar o Registry **dentro do JLShell**.
Veja [o guia da CLI](jls-registrer/docs/CLI.md) para conexão e limites do backend.

## Tempo nativo

Durações são valores próprios do runtime, normalizados internamente em milissegundos. As unidades aceitam nomes em português e inglês, incluindo `ms`, `seg/sec`, `min`, `hr/hrs` e dias.

```jls
va intervalo = 100 ms

va timer = tempo.cada(intervalo, func() {
    mostrar(tempo.agora())
})

esperar(500 ms)
timer.cancelar()
```

`tempo.depois`/`time.after` dispara uma única vez, como `setTimeout`. `tempo.cada`/`time.every` é repetitivo, como `setInterval`, e permanece ativo até `cancelar`/`cancel`.

Os mesmos recursos em inglês são `wait`, `time.now`, `time.after`, `time.every` e `timer.cancel`.
`tempo.agora()` e `time.now()` usam o fuso local do sistema e retornam campos numéricos de ano, mês, dia, hora, minuto, segundo e milissegundo (com nomes equivalentes em inglês).
`tempo.agora(hr)` e `time.now(hr)` recebem o seletor nativo `hr`, sem aspas, e retornam um número inteiro de 0 a 23. O objeto completo continua disponível sem argumento.
Ao serem enviados para `mostrar`/`show`, são formatados como `04/09/2026 11:46:36` em português e `2026-09-04 11:46:36` em inglês. A serialização JSON continua preservando todos os campos, incluindo milissegundos.

## Funções

A forma nomeada padrão da JLScript omite palavras-chave. `func` com nome é uma forma explícita equivalente; sem nome, produz uma função anônima de primeira classe para callbacks.

```jls
soma(a, b) {
    retorne a + b
}

func somaExplicita(a, b) {
    retorne a + b
}

va callback = func(valor) {
    mostrar(valor)
}
```

Funções podem ser guardadas em variáveis, passadas como argumentos e retornadas. Funções anônimas preservam todo o ambiente léxico necessário por meio de uma closure pertencente ao objeto `Function`.

## Dispositivos Android

`#connector` cria conexões; `#mobile` consome uma conexão sem recriá-la. `connector.ip()` é TCP genérico, enquanto `connector.adb()` usa o ADB real e respeita integralmente a autorização do Android.

```jls
import #connector
import #mobile

let connection = connector.adb("192.168.1.2", 37641, timeout = 2 seconds)
let phone = mobile.connect(connection)
show(phone.stats())
```

Veja arquitetura, estados, seleção por serial, timeout e diagnóstico em [docs/CONNECTOR_MOBILE.md](docs/CONNECTOR_MOBILE.md).
