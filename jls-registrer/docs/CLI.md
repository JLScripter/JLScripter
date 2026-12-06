# JLS Registry CLI

## Abrir

Abra o terminal JLScript com `jls`. **Dentro do JLShell**, digite:

```text
jls> jlsr
```

`jls-registry` é equivalente. O menu ocupa a mesma janela; Q/Ctrl+C encerram
somente o Registry e voltam ao prompt `jls>`. As variáveis do JLShell são mantidas.
Todos os comandos deste guia, inclusive `jlsr login` e `jlsr send`, podem ser
digitados nesse prompt; não é preciso abrir PowerShell nem executar `npm link`.

A CLI usa Node.js 24+, sem duplicar o runtime da linguagem. A versão da CLI
continua 0.2.0; a versão do JLScript exibida e o lint são consultados no mesmo
executável que abriu o JLShell. O componente instalado fica em
`tools/jls-registrer/{cli,shared}`. No checkout, usa `jls-registrer/` ao lado do
`CMakeLists.txt`. `JLS_REGISTRY_HOME` e `JLS_REGISTRY_NODE` permitem selecionar
explicitamente a pasta e o executável Node. Um componente ausente gera uma
mensagem e devolve o prompt, sem tentar interpretar `jlsr` como código `.jls`.

Para compatibilidade e automação, a execução externa `node cli/index.mjs` e os
aliases globais opcionais de `npm link` continuam disponíveis.

Por padrão o backend de desenvolvimento é `http://127.0.0.1:5178` (`npm run dev`). `--server`, `JLS_REG_SERVER` ou a conexão salva selecionam outra origem. Destinos remotos exigem HTTPS. O endereço da prévia estática não é um backend Node/SQLite.

## Tela e teclado

Sem sessão: Entrar, Criar conta, Documentação, Configurações, Ver versão, Atualizar conexão e Sair.

Autenticado: Minhas APIs, Minhas bibliotecas, Enviar projeto, Segurança, Configurações, Conta, Cache, Atualizar conexão e Sair.

- ↑/↓: navegar; Enter: selecionar; Esc: voltar.
- Q/Ctrl+C: sair; durante autorização de login, Esc/Ctrl+C cancelam a espera.
- Listas de projetos têm paginação e atualização pelo backend.
- `NO_COLOR=1` ou `--no-color`: sem cores; `JLSR_ASCII=1`: bordas ASCII.
- Saída redirecionada ou TERM=dumb fora do Windows: modo textual sem menus bloqueantes. No Windows, um console TTY real mantém navegação mesmo com TERM=dumb. `--json` preserva resultados de consultas em JSON; erros vão para stderr.

O fechamento restaura raw mode e cursor, sem manter um processo preso ao leitor do teclado. Dados vindos do servidor são sanitizados antes da apresentação para impedir injeção de comandos de terminal.

## Conta

```text
jlsr login
jlsr login google
jlsr login github
jlsr login facebook
jlsr login g
jlsr login gh
jlsr login f
jlsr whoami
jlsr logout
```

`login` interativo abre seleção de provedor e também permite a conta local do Registry/e-mail. O navegador recebe o código do dispositivo e o usuário aprova no site. `--no-browser` permite abrir a URL manualmente. Sem TTY, o fluxo mostra a URL/código sem abrir navegador automaticamente, permitindo automação de testes.

Login social exige credenciais OAuth reais no servidor. Sem elas, a CLI retorna o erro do backend. Nova identidade precisa concluir o cadastro de perfil no site. O terminal nunca pede senha de Google/GitHub/Facebook. Tokens são salvos no Windows Credential Manager e não são exibidos.

## Enviar e consultar

```text
jlsr send <caminho.jls> --api
jlsr send <caminho.jls> --lib --version 1.0.0 --description "Descrição pública"
jlsr ls
jlsr list
jlsr -l
```

Um arquivo .jls por envio, até 512 KiB. A análise chama o `lint` do JLScript instalado sem executar o programa. Erro sintático interrompe antes do upload. Se o runtime não for localizado, a validação não é apresentada como concluída. `JLS_REG_JLS_PATH` permite selecionar o executável do compilador explicitamente.

Arquivo é lido, codificado em UTF-8 e recebe SHA-256; arquivo alterado durante lint é recusado. A confirmação interativa explica publicação pública de bibliotecas e ausência de criptografia de artefatos. Dependências, rotas e segurança semântica não são certificadas apenas por lint. Não são criadas pastas `secure/` ou cópias criptografadas fictícias.

O exemplo `api.jls` usa nome `api` no namespace privado do proprietário; `api` continua reservado para bibliotecas nativas. `--name` escolhe outro nome. Envios de API criam deployments históricos no projeto existente. Código continua salvo depois que a CLI fecha; isso não significa execução 24h.

## Projetos de API

```text
jlsr <nome> --api check
jlsr <nome> --api port
jlsr <nome> --api start
jlsr <nome> --api stop
jlsr <nome> --api restart
jlsr <nome> --api enable
jlsr <nome> --api disable
jlsr <nome> --api status
jlsr <nome> --api logs
jlsr <nome> --api setting
jlsr <nome> --api share
jlsr <nome> --api delete
```

Status/check/port consultam o backend. `check` valida a integridade da fonte, mas não inventa health de runtime. Enable/disable alteram disponibilidade do registro. Configurações individuais permitem descrição e visibilidade com revisão; não alteram todos os projetos.

Start/stop/restart e logs de execução **continuam indisponíveis sem runner isolado**. URL/porta pública não são geradas por uma tela da CLI. Share depende de ACL ainda não implementada. Variáveis, domínio e limites de runtime são apresentados como indisponíveis, sem formulários que prometam salvar algo inexistente.

## Bibliotecas

```text
jlsr <nome> --lib check
jlsr <nome> --lib status
jlsr <nome> --lib logs
jlsr <nome> --lib setting
jlsr <nome> --lib share
jlsr <nome> --lib delete
```

Logs são eventos reais do Registry, não execução de biblioteca. `logs --live` consulta novos eventos a cada dois segundos; Esc/Ctrl+C interrompem em terminal interativo. Sem TTY, live é um streaming explícito e continua até o processo ser interrompido. Não há porcentagem de progresso simulada.

Versões publicadas são imutáveis. O menu permite descrição e consulta de versões; biblioteca permanece pública nesta fase. Instalação pela CLI complementar: `jlsr download <nome> --version <versão>`. Integração com `jls install` ainda não foi implementada.

## Exclusão e confirmação

Delete exige nome exato, confirmação e confirmação final; por segurança, a primeira opção é sempre cancelar/não. A operação **arquiva**, preservando o histórico. `jlsr <nome> --api restore` ou `--lib restore` recupera o projeto. Não há mensagem dizendo “excluído definitivamente” quando o backend apenas arquivou.

Disable também exige duas confirmações. Stop/restart pedem confirmação. Para uso não interativo, `--yes` é a autorização explícita. Uma confirmação cancelada não envia mutação.

## Segurança, configurações e criptografia

```text
jlsr setting
jlsr security
jlsr decrypt <nome> --api
jlsr decrypt <nome> --lib
```

O menu Settings agrupa Conta, Segurança, Criptografia, APIs, Bibliotecas, Privacidade, Dados, Compartilhamento, Deploy, Rede, Cache, Logs, Autenticação, Dispositivos, Aparência, Atualizações e Restaurar padrões. Se uma categoria ainda não tem implementação, a tela diz isso explicitamente, sem persistir um sucesso falso.

Idioma preferido, visibilidade inicial e restauração dos padrões usam a revisão atual de `user_settings`. O site recebe o evento do backend; localStorage não decide o estado da conta. Idioma preferido en-US não significa que a interface desta versão esteja totalmente traduzida.

Security mostra sessão e dispositivos consultados, origem HTTPS ou HTTP de desenvolvimento e armazenamento da chave. Não mostra “nenhum problema” como auditoria completa. Criptografia/descriptografia de artefatos ainda não existem: decrypt exige autorização/propriedade e retorna `REG_CRYPTO_UNAVAILABLE`, sem gerar cópia. SHA-256 e cofre de credenciais não são confundidos com criptografia de código.

## Cache e atualização

```text
jlsr cache
jlsr cache clear
jlsr cache clear --yes
jlsr update
jlsr -up
```

Cache local contém somente metadados públicos de releases e fontes públicas verificadas após download, limitado a 10 MiB/1000 registros. Não serve como estado offline de conta/API. Limpeza seleciona apenas registros do formato gerenciado e recusa diretório redirecionado por junction/symlink. Sessão, credenciais, fonte local e destino baixado pelo usuário ficam preservados. Uma limpeza não pode ser desfeita, mas o cache pode ser reconstruído por downloads/consultas; nenhum projeto é apagado.

`JLS_REG_CACHE` seleciona outro diretório. O backend continua sendo a única fonte de status. Update consulta o endpoint de releases e exibe ausência de canal instalável; não baixa nem executa instalador sem implementação/autorização correspondentes.

## Versão, ajuda e automação

```text
jlsr --version
jlsr -v
jlsr help
jlsr help api
jlsr help lib
jlsr help send
jlsr ls --json
jlsr minha-api --api status --json
jlsr setting --language pt-BR --visibility PRIVATE --json
```

Ajuda e versão funcionam sem backend/login. O alias legado `jls-reg` e os comandos publish/deploy/download/status continuam disponíveis. `jlsr` sem argumentos agora abre a tela inicial, em vez de ser alias de whoami.

## Arquivos e impacto

- `cli/index.mjs`: entrada e tratamento de saída/erros, sem regras de negócio.
- `cli/application.mjs`: coordenação dos comandos e integração HTTP.
- `cli/menus.mjs`: navegação hierárquica.
- `cli/terminal.mjs`: teclado, layout, cores, cancelamento e restauração.
- `cli/presentation.mjs`: apresentação do estado real.
- `cli/source.mjs`: arquivo, hash e análise pelo compilador real.
- `cli/cache.mjs`: cache público e limpeza delimitada.
- `cli/browser.mjs`: abertura sem shell de URLs validadas.
- `shared/contract.mjs`: catálogo de comandos consumido por CLI, API e documentação do site.
- `server/app.mjs`: metadados reais de sessão e resposta explícita para decrypt indisponível.

Scanner, parser, interpreter, runtime e extensão VS Code não foram modificados. Nova dependência npm: **nenhuma**. O frontend só ganhou a entrada `?register=1` para abrir o cadastro solicitado pela CLI e o catálogo compartilhado atualizado.

## Verificação

Testes automatizados cobrem teclado, limpeza de listeners, cancelamento, NO_COLOR, escape injection, aliases, cache/junctions, confirmação forte, envio por processo CLI, lint de código válido/inválido usando o executável JLScript real e comunicação HTTP/SQLite. Foi executado terminal Windows real via PTY: setas → Configurações → Esc → tela inicial → Q; a saída não mantém o processo preso.

Provedores OAuth reais, runner, criptografia de artefatos, ACL, instalação automática de atualizações, pastas/multifile e hospedagem permanente continuam pendentes e não são apresentados como finalizados.
