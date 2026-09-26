# JLScript v2.3.0

Linguagem de programação em português, com CLI, interpretador, biblioteca padrão e extensão para VS Code.

## Destaques desta versão

- `api(url)` para consultas GET HTTPS com retorno estruturado;
- `#watch` com consulta de APIs, sites e filtros de conteúdo;
- funções curtas: `soma(a, b) { }`;
- recursos nativos de console, confirmação, progresso e conversões;
- durações e timers nativos com `esperar`, `tempo.agora`, `tempo.depois` e `tempo.cada`;
- conexões autorizadas com Android por USB/IP através de `#connector` e `#mobile`;
- extensão VS Code 2.3.0 com novos snippets, hover e cores de sintaxe.

## Instalação no Windows

Baixe `JLScript-2.3.0-windows-x64-setup.exe` na Release. Após instalar:

```powershell
jls version
jls --help
```

Consulte [docs/INSTALL.md](docs/INSTALL.md) e [docs/CHANGELOG.md](docs/CHANGELOG.md).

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
