# JLS Registrer

Plataforma do ecossistema JLScript para descobrir bibliotecas, publicar código `.jls` e preparar projetos de API. React + Vite em português, interface escura e backend próprio com SQLite.

## Backend 0.2.0: site e terminal sincronizados

O backend é a única fonte de estado. O site e os comandos **`jlsr` / `jls-registry`** utilizam o mesmo `shared/registry-client.mjs` e a API **`/api/v1`**. O alias antigo `jls-reg` continua funcionando. A versão do Registry é independente da versão 3.2.0 da linguagem JLScript.

Projetos de API têm identidade estável, deployments históricos, revisão, arquivamento/restauração e integridade SHA-256. Configurações da conta são compartilhadas entre os clientes. SSE autenticado atualiza a tela quando o terminal publica ou modifica um projeto; não há um segundo estado no navegador.

Consulte o [relatório completo do backend](docs/BACKEND.md), o contrato em `/api/v1/openapi.json` e `jlsr help`. Capacidades ainda indisponíveis são anunciadas em `/api/v1/health` e geram erros explícitos, não sucessos simulados.

## Terminal interativo

Abra **`jls`** e digite **`jlsr`** ou **`jls-registry`** **dentro do JLShell**
(`jls>`). A tela inicial abre na mesma janela. Use ↑/↓ e Enter; Esc volta;
Q/Ctrl+C encerram o Registry e devolvem o prompt da linguagem. Conta, projetos,
publicação, configurações, segurança e cache têm menus próprios. Comandos diretos
como `jlsr login` e `jlsr ls` também funcionam nesse prompt, sem `npm link`.
O modo sem TTY não fica aguardando teclas e `--json` mantém consultas automatizáveis.

O envio de um `.jls` consulta `jls lint` do runtime instalado antes de publicar. Pastas/multifile continuam indisponíveis. O terminal não gera `secure/`, URL pública ou confirmação de criptografia fictícia. Recursos sem backend apropriado apresentam erro explícito.

[Guia completo da CLI e dos comandos](docs/CLI.md). Use `NO_COLOR=1` ou `--no-color` para desligar cores, e `JLSR_ASCII=1` para bordas ASCII.

## Disponível nesta versão

- Catálogo pesquisável de 12 bibliotecas nativas, categorias, exemplos e detalhes.
- Cadastro e login por e-mail/senha, perfil, sessão e logout reais.
- Publicação de **um arquivo `.jls` por versão**, versões imutáveis, SHA-256 e download verificável. Nomes oficiais são reservados.
- Login da CLI com código temporário e autorização explícita no navegador; chaves revogáveis.
- Upload de APIs como rascunhos persistidos. **Nenhum upload é executado.**
- Histórico da conta, consentimento de cookies e movimento reduzido.
- Adaptadores OAuth Google/GitHub/Facebook, habilitados somente com configuração completa.

## Limites importantes

**Esta versão não hospeda APIs `.jls` 24h.** Ainda não há servidor. O backend cuida de contas, metadados e código; iniciar uma API retorna HTTP 503 explicando a falta do runner. Não há contador fictício de uptime nem processo iniciado silenciosamente.

A prévia hospedada em Sites contém **somente o frontend estático**, com acesso privado. Node/SQLite e o runtime JLScript não são executáveis no ambiente Workers de Sites. A prévia informa quando o backend está indisponível e não simula login ou publicação.

Bibliotecas nativas (`import #api`, por exemplo) vêm do runtime. Publicações da comunidade são arquivos para download e revisão; **não são automaticamente integradas ao gerenciador `jls install` existente**. O JLShell encaminha os comandos ao cliente Registry, sem acoplar Lexer/Parser/Interpreter ao backend. Os aliases externos permanecem disponíveis para automação.

Não estão implementados: recuperação de senha, verificação de e-mail por mensagem, vinculação de identidades existentes, pacotes multifile/dependências, runner, domínios de API ou assinatura de pacotes. Não exponha esta versão como serviço público sem revisar esses requisitos.

## Rodar localmente

Requisitos: Node.js **24+** e npm. JLScript é necessário somente para executar os exemplos `.jls`.

```powershell
cd D:\JLScripter\jls-registrer
npm ci
npm run dev
```

Abra `http://127.0.0.1:5178`. O backend escuta em `127.0.0.1:4310`; Vite encaminha `/api`. Use o host exato `127.0.0.1`, alinhado a `APP_ORIGIN`, sem misturá-lo com `localhost`.

Crie uma conta na interface. Não reutilize senha pessoal em testes. Dados ficam em `data/registrer.db`, ignorado pelo Git. Copie `.env.example` para `.env` se precisar de configuração; nunca publique esse arquivo ou envie segredos pelo chat.

## Terminal

Sem instalação global, na pasta do projeto:

```powershell
node cli/index.mjs login --server http://127.0.0.1:5178
node cli/index.mjs whoami
node cli/index.mjs publish examples/saudacao.jls --name minha-saudacao --version 1.0.0 --description "Minha primeira biblioteca JLScript."
node cli/index.mjs download minha-saudacao --version 1.0.0 --out saudacao-baixada.jls
node cli/index.mjs deploy examples/api.jls --name minha-api
node cli/index.mjs status
node cli/index.mjs logout
```

`npm link` disponibiliza `jlsr`, `jls-registry` e `jls-reg`. A CLI mostra uma URL e um código para autorizar pelo navegador; o código expira em 10 minutos. A chave de dispositivo vence em 90 dias e pode ser revogada no site. No Windows, o segredo fica no **Windows Credential Manager**; `~/.jls-registrer/connection.json` guarda somente o endereço e a referência da credencial. Em outros sistemas há fallback explícito para arquivo 0600, sem integração com Keychain/keyring nesta versão. Arquivos de conexão legados em texto continuam compatíveis: refaça o login para migrar para o cofre do Windows.

```powershell
npm link
jlsr login --server http://127.0.0.1:5178
jlsr
jlsr send examples/api.jls --api --name minha-api
jlsr minha-api --api check
jlsr ls
jlsr setting --language pt-BR --visibility PRIVATE
jlsr minha-api --api delete --yes
jlsr minha-api --api restore
```

Automação pode usar `JLS_REG_SERVER` e `JLS_REG_TOKEN`, sem passar tokens por argumentos. `JLS_REG_CONFIG` seleciona outro arquivo de conexão. HTTP é aceito apenas em loopback; destinos remotos precisam de HTTPS. Downloads conferem SHA-256 e recusam sobrescrever arquivos.

## OAuth social

Configure aplicativos nos portais oficiais e as variáveis no `.env` do **backend próprio**:

| Provedor | Variáveis                                                              | Callback                                  |
| -------- | ---------------------------------------------------------------------- | ----------------------------------------- |
| Google   | `GOOGLE_CLIENT_ID`, `GOOGLE_CLIENT_SECRET`                             | `{APP_ORIGIN}/api/auth/google/callback`   |
| GitHub   | `GITHUB_CLIENT_ID`, `GITHUB_CLIENT_SECRET`                             | `{APP_ORIGIN}/api/auth/github/callback`   |
| Facebook | `FACEBOOK_CLIENT_ID`, `FACEBOOK_CLIENT_SECRET`, `FACEBOOK_API_VERSION` | `{APP_ORIGIN}/api/auth/facebook/callback` |

A versão Graph do Facebook deve ser suportada pelo aplicativo, no formato `vN.N`; não é presumida pelo código. Sem configuração, os botões mostram “Configurar”. **Credenciais reais não foram fornecidas nem testadas**. O início do fluxo, PKCE Google/GitHub, estado único vinculado ao navegador e rejeição de callbacks inválidos foram testados localmente. Aprovação/verificação pelo provedor pode ser necessária. Identidades não são mescladas automaticamente por coincidência de e-mail.

Referências: [Google](https://developers.google.com/identity/protocols/oauth2/web-server), [GitHub](https://docs.github.com/en/apps/oauth-apps/building-oauth-apps/authorizing-oauth-apps), [Facebook](https://developers.facebook.com/docs/facebook-login/).

## Build e validação

```powershell
npm test
npm run build
node scripts/verify-jls.mjs D:\JLScripter\bin\jls.exe
```

Testes usam HTTP, SQLite temporário, processos CLI externos, arquivo `.jls` real, comparação do download, permissões entre contas e reinício do banco. Não criam contas em serviços externos nem enviam e-mails.

O verificador opcional usa o runtime: confere sintaxe dos 12 exemplos, executa sete módulos sem GUI/arquivos externos, testa retorno e consulta uma API HTTP em `3078`, verificando que permanece ativa até ser encerrada. Áudio/imagem precisam dos arquivos indicados; UI precisa de desktop Windows. Isso não declara reprodução de áudio ou validação visual de UI nativa.

## Arquitetura

```text
src/                     React: layout, páginas, componentes, acesso HTTP
shared/catalog.json      Catálogo compartilhado por frontend e backend
server/app.mjs           Rotas, autorização e controle de publicação
server/auth.mjs          Senhas, sessões e chaves
server/oauth.mjs         Adaptadores sociais
server/database.mjs      SQLite e esquema
cli/index.mjs            Conexão, publicação, download e rascunhos
examples/                Arquivos JLScript reais
tests/                   Integração, segurança, persistência e CLI
scripts/                 Desenvolvimento e validação
.openai/hosting.json     Identidade da prévia privada do frontend
```

A interface e CLI usam `/api/v1`; `/api` permanece compatível para clientes antigos. `server/projects.mjs` concentra regras de projeto, publicação, revisão e idempotência; `server/registry.mjs` faz consultas paginadas sem carregar fontes no catálogo; `server/events.mjs` persiste auditoria e transmite eventos somente depois do commit. Nunca há acesso do frontend/CLI ao SQLite. Nenhuma mudança foi feita no scanner, parser, runtime ou extensão VS Code do JLScript.

SQLite facilita a instalação, mas este backend é de **instância única**. Rate limiting é local ao processo. Escala horizontal exige banco apropriado e limites compartilhados, não várias cópias no mesmo volume de rede.

## Para hospedagem própria

1. Disponibilizar servidor, domínio e proxy HTTPS. Configurar `NODE_ENV=production`, `APP_ORIGIN=https://seu-dominio` e volume persistente. Produção sem HTTPS é recusada.
2. Executar `npm ci`, `npm run build` e `npm start` sob um supervisor. O backend serve `dist/`; o proxy encaminha páginas e `/api`. Não expor a porta interna diretamente.
3. Definir backups/restauração, SMTP para verificação/recuperação, cotas, prevenção de abuso, monitoramento e retenção de dados.
4. Construir **runner separado e isolado** com runtime compatível, autenticação de controle, usuário sem privilégios, filesystem descartável, limites de CPU/memória/processos/tempo, egress filtrado e proxy de rotas. Só então habilitar iniciar/parar/logs. Recursos Win32 não são automaticamente portáveis para um servidor Linux.

Para testar o build local sem Vite: `npm run build`, `npm start` e abra `http://127.0.0.1:4310`. Deixe `APP_ORIGIN` vazio em desenvolvimento para os scripts escolherem a origem correta. Em produção, ela deve ser explícita e HTTPS. Dados são resolvidos relativamente à pasta do projeto, não à pasta de onde o comando foi chamado.

`RUNNER_URL` e `RUNNER_TOKEN` são reservas de configuração futura; **não ativam execução**. Hospedar código de terceiros sem isolamento não é uma alternativa segura.
