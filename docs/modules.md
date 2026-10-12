# Bibliotecas oficiais JLScript

Bibliotecas oficiais usam `import #nome`. O alias pode ser declarado com
`como` ou `as`, inclusive em importações múltiplas:

```jls
import [#file como arquivo, #database como db, #env, #log]
import [#audio as sound, #json as data]
```

Quando há alias, somente o alias é criado no escopo. Os valores retornados são
valores JLScript reais (objeto, lista, número, booleano ou texto), não JSON
disfarçado de string. Falhas entram no diagnóstico oficial JLScript.

As bibliotecas estabilizadas convergem os nomes PT/EN para a mesma função
nativa. Exemplos: `file.ler/read`, `database.buscar/query`,
`process.executar/run`, `thread.esperar/wait`, `image.salvar/save` e
`crypto.aes.criptografar/encrypt`. O teste `official_library_aliases_en`
exercita esses aliases pela CLI real; não existem duas implementações por idioma.

## `#file`

Arquivos: `ler`, `escrever`, `adicionar`, `existe`, `copiar`, `mover`,
`excluir`, `tamanho` e `info`. Diretórios ficam em `file.pasta`: `criar`,
`listar`, `excluir`, `existe`, `copiar` e `mover`.

```jls
import #file como arquivo
arquivo.escrever("dados.txt", "Olá")
mostrar(arquivo.info("dados.txt").tamanho)
```

## `#database`

`database.sqlite(caminho)` continua abrindo SQLite embutido. A API comum
`database.conectar/connect(uri)` escolhe o driver: `sqlite://app.db` não exige
pacote; `postgresql://...` e `postgres://...` usam o provider real instalado
por `jls install postgresql` (Windows x64 nesta distribuição).

O banco oferece `executar/execute`, `buscar/query`, `buscarUm/queryOne`,
`iniciar/begin`, `confirmar/commit`, `cancelar/rollback`, `ultimoId/lastId`,
`alterados/changes`, `fechar/close` e `capacidades/capabilities`. Use `?` e uma
lista para binding seguro. PostgreSQL também aceita `$1`, `$2`, etc.; obtenha
IDs por `INSERT ... RETURNING id`, pois `lastId` não é suportado nesse driver.
MySQL, MariaDB e SQL Server ainda não têm adaptadores implementados. Falhas SQL
entram em `JL860`; provider ausente em `JL881` e incompatível em `JL882`.
Veja [pacotes/providers e testes reais](PACKAGE_MANAGER.md).

```jls
import #database como db
va banco = db.sqlite("app.db")
banco.executar("INSERT INTO itens(nome) VALUES (?)", ["Livro"])
mostrar(banco.buscar("SELECT * FROM itens"))
banco.fechar()
```

## `#crypto`

Hashes `sha1`, `sha256`, `sha512`, `uuid`, `random`, Base64 em
`crypto.base64`, HMAC-SHA256 em `crypto.hmac` e AES-256-GCM autenticado em
`crypto.aes`. Uma chave AES é texto Base64 gerado por `crypto.aes.chave()`.

## `#process`

`executar(comando)` usa o shell e retorna `{saida, erro, codigo}`. Para evitar
concatenação insegura, `iniciar(programa, argumentos)` preserva cada argumento
e retorna processo com `pid`, `ativo()`, `esperar()` e `encerrar()`.
`listar()` e `existe(pid)` consultam processos reais.

## `#env`

`get`, `tem`, `set`, `remover` e `carregar`. O leitor `.env` aceita comentários,
valores simples e valores entre aspas; nunca imprime segredos automaticamente.

## `#net`

`dns`, `ping`, `hostname` e `ipLocal`. `net.tcp.conectar` retorna cliente com
`enviar`, `receber`, `on("dados", callback)` e `fechar`. `net.tcp.servidor`
escuta loopback e entrega conexões por `on("conexao", callback)`. UDP oferece
`net.udp.criar().enviar(host, porta, dados)`. `#net` não gerencia dispositivos;
isso continua sendo responsabilidade de `#connector`/`#mobile`.

## `#thread`

`thread.criar(callback)` cria uma tarefa com `iniciar`, `esperar`, `ativa` e
`finalizada`; `thread.executar(lista)` inicia todas e aguarda os resultados.
Cada callback roda em um interpretador isolado. Variáveis mutáveis externas não
são compartilhadas, evitando data races; passe dados por retorno/argumentos em
vez de depender do escopo chamador.

## `#test`

O módulo é chamável: `teste("nome", func() { ... })`. Assertions: `igual`,
`diferente`, `verdadeiro`, `falso`, `maior`, `menor`, `nulo`, `naoNulo`,
`contem` e `erro`. `jls test` procura `tests/**/*.test.jls` que importem `#test`, executa os testes e
retorna código diferente de zero se algum falhar.

## `#log`

`debug`, `info`, `aviso`, `erro`, `arquivo`, `nivel` e `formato`. Contexto é
objeto JLScript; formatos disponíveis: `texto` e `json`.

## `#compress`

`criar`, `extrair` e `listar` trabalham com ZIP real; `gzip` e `gunzip` com
GZIP. A extração rejeita caminhos absolutos e `..` para impedir Zip Slip.

## `#csv`

`ler` transforma cabeçalho/linhas em lista de objetos e `escrever` faz o
inverso. A opção `{ separador: ";" }` é aceita. Aspas, escapes, separadores em
campos, quebras de linha e UTF-8 são preservados.

## `#xml`

`parse`, `ler`, `criar` e `salvar`. Elementos repetidos viram listas;
atributos ficam em `@atributos` e texto misto em `#texto`. DTD e entidades
externas são bloqueados; somente entidades XML predefinidas e numéricas são
decodificadas.

## `#cli`

`cli.criar(nome)` retorna app com `comando`, `arg`, `flag`, `versao` e
`executar`. Argumentos chegam após o arquivo: `jls run app.jls ola --nome Lucas`.
Ajuda e versão são automáticas via `--help`/`--version`.

## `#email`

`email.smtp(config)` cria cliente SMTP com `enviar`. Suporta texto, HTML e
anexos MIME. TLS, hostname e certificado são verificados por padrão. SMTP sem
TLS só é permitido em loopback para testes locais. Senhas não são registradas.

## `#image`

`image.abrir` lê PNG, JPEG ou BMP. O objeto expõe `largura`, `altura`, `formato`,
`redimensionar`, `cortar`, `girar` (múltiplos de 90), `espelhar` e `salvar` em
PNG/JPEG/BMP. Dimensões excessivas são rejeitadas antes da decodificação.

## `#audio`

`audio.abrir/open` aceita WAV PCM de 8/16/24/32 bits. O objeto expõe
`duracao/duration`, `posicao/position`, `estado/state`, `canais/channels`,
`taxa/sampleRate`, `cortar/cut`, `volume`, `salvar/save`, `tocar/play`,
`pausar/pause`, `continuar/resume` e `parar/stop`. Corte aceita
`som.cortar(inicio: 10 segundos, fim: 30 segundos)`.

No Windows, a reprodução usa o dispositivo de saída real através de `waveOut`.
O objeto mantém o processo vivo até o buffer terminar quando ainda está tocando.
MP3/AAC retornam `JL851`; nenhum formato é anunciado sem decoder real.
O teste público usa um WAV PCM real versionado, portanto pode ser executado
diretamente com `jls run tests/modules/audio/audio.test.jls`.

## `#style`

`style({...})` cria um modelo visual nativo e validado, sem converter o valor
para CSS. O modelo representa dimensões, cores, espaçamento, bordas, texto,
layout, posição, estados, transições, transformações, sombras e regras
responsivas. Isso não significa que todo backend renderize toda propriedade:
o Win32 atual cobre o subconjunto documentado na matriz de compatibilidade.
Nomes em inglês são aliases normalizados para o modelo canônico em português.
`style.juntar` compõe estilos sem alterar a base e `style.tema` cria coleções
livres de tokens. Consulte [STYLE.md](STYLE.md) e
[UI_COMPATIBILITY.md](UI_COMPATIBILITY.md).

## `#ui`

`ui.janela()`/`ui.window()` cria uma janela nativa Windows sem abri-la
imediatamente. A UI declarativa V2 oferece contêineres, títulos, texto,
formulários, listas e tabelas; atributos PT/EN; medidas `px`, `%`, `vw`, `vh`,
`rem` e `em`; estilos por tipo, classe, ID e estilo direto; e controles Win32
reais. `app.abrir()`/`app.open()` mantém o processo ativo até o fechamento.
Consulte [UI.md](UI.md).

## Modos de execução

- `jls run`: todos os módulos acima usam o runtime oficial.
- `jls compile`: preserva imports, aliases, chamadas e argumentos nomeados no
  `.jlb`; ainda não há executor de bytecode neste projeto.
- `jls build`: o backend C++ atual cobre o subconjunto básico da linguagem e
  não liga módulos nativos. Ele deve rejeitar programas que dependem deles em
  vez de gerar executável incorreto.
