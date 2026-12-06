# JLS Registry — backend e sincronização 0.2.0

Entrega local em `D:\JLScripter\jls-registrer`. Este relatório distingue o que foi executado do que ainda falta no prompt mestre. Não representa conclusão de todas as oito fases.

## 1. Arquitetura

React e CLI → `shared/registry-client.mjs` → HTTP `/api/v1` → serviços → SQLite.

O backend é a única fonte de estado. `server/app.mjs` integra transporte, autorização e serviços; `projects.mjs` concentra regras; `registry.mjs` consulta catálogo; `events.mjs` faz transações/auditoria/SSE; `http.mjs` limita e valida entradas. A CLI não abre o banco. O site não guarda estado de projeto no localStorage. Preferências visuais locais são separadas das preferências da conta.

Esta alteração não modifica lexer, parser, runtime, bibliotecas C++, extensão VS Code ou o gerenciador nativo `jls install`. O Registry usa versão própria 0.2.0, sem alterar a linguagem JLScript 3.2.0.

## 2. Autenticação

Cadastro/login por e-mail usam scrypt; sessão HttpOnly/SameSite, origem exata e CSRF nas escritas web. Tokens de dispositivo são opacos; só SHA-256 fica no servidor. Expiração de 90 dias, quota de 20 chaves ativas, dispositivo/plataforma/provedor e revogação imediata.

Login do terminal gera código de 10 minutos. O usuário entra no site e aprova explicitamente; o token é entregue uma única vez. Chaves de CLI não podem emitir novas chaves nem autorizar dispositivos. Senhas de Google/GitHub/Facebook nunca passam pela CLI.

Adaptadores OAuth existentes preservam state vinculado ao navegador e PKCE Google/GitHub. Nova identidade social fica pendente até confirmação explícita do perfil; não há vinculação silenciosa por coincidência de e-mail. O retorno preserva a página de autorização do dispositivo. **Não foram fornecidas credenciais OAuth reais**, portanto o fluxo externo completo não foi validado. O teste de conclusão de cadastro usa um registro pendente local controlado, não uma autenticação simulada apresentada como real.

No Windows o segredo da CLI é guardado no Credential Manager via WinCred, nunca em argumento de processo. O JSON guarda referência/servidor. Login, leitura e remoção no cofre foram executados nos testes Windows. Linux/macOS usam fallback 0600; Keychain/keyring e rotação automática ainda faltam. Conexões legadas em texto exigem novo login para migrar.

## 3. Banco

SQLite com WAL, foreign keys e busy timeout. Migrations transacionais versionadas:

- V1: users, identities, sessions, tokens, packages, versions, deployments, events, devices, oauth.
- V2: vencimento, hashes e índices.
- V3: projects, user_settings, idempotency; associação de pacotes/deployments, revisões, escopos e metadados de dispositivo.
- V4: registrations pendentes, com expiração e proteção de confirmação.

Migração V1 real testada com usuário, biblioteca e API pré-existentes: fonte, SHA, relações e integridade preservados. Banco de versão futura é recusado sem alteração. Não foram apagados bancos do usuário.

O limite de instância única é deliberado: SQLite e EventEmitter não fornecem locks distribuídos nem propagação entre vários nós. Escala horizontal exige migração de banco, barramento e rate limiting compartilhado. Backups automatizados, criptografados e restauração operacional ainda não implementados; antes de migração em produção, pare a instância e preserve banco e arquivos WAL/SHM presentes.

## 4. API

Prefixo oficial `/api/v1`; compatibilidade `/api` preservada. Erros V1 contêm `error.code`, `message`, `details` e `requestId`. Cabeçalhos incluem versão e ID da requisição. OpenAPI em `/api/v1/openapi.json`; comandos/capacidades em `/api/v1/commands`.

Principais rotas:

| Área           | Rotas relativas a `/api/v1`                                                                   |
| -------------- | --------------------------------------------------------------------------------------------- |
| Saúde/contrato | GET health, commands, openapi.json                                                            |
| Conta          | GET me, auth/session, account; PATCH profile                                                  |
| Auth           | POST auth/register, auth/login, auth/logout; GET/POST auth/registration                       |
| Dispositivos   | POST auth/device, auth/device/poll, auth/device/approve                                       |
| Segurança      | GET security/sessions; POST tokens; DELETE tokens/:id, connection                             |
| Projetos       | GET projects; POST apis, libs                                                                 |
| API            | GET apis/:ref/status, check, port, setting, deployments                                       |
| Alterações     | PATCH apis/:ref ou libs/:ref; POST :ref/enable, disable, delete, restore; libs/:ref/deprecate |
| Libs públicas  | GET libs, libs/:name, libs/:name/versions, libs/:name/versions/:version/source                |
| Settings       | GET/PATCH settings                                                                            |
| Eventos        | GET events, events/stream                                                                     |

APIs start/stop/restart/logs e compartilhamento retornam 503 por indisponibilidade real. `registry/cli/release` informa versão local e ausência de canal de download, sem afirmar que consultou um servidor de releases. OpenAPI documenta o núcleo; não substitui validação em serviços nem cobre ainda todo endpoint de compatibilidade.

## 5. JLSR

`npm link` instala os aliases `jlsr`, `jls-registry`, `jls-reg`. `jlsr --version` e `jls-registry --version` foram executados: **jlsr 0.2.0**.

Conectados ao backend: login [g/google/gh/github/f/facebook], whoami (também sem argumentos), ls/list/-l, send --api/--lib, status/check/port, enable/disable/delete/restore, setting, security, logout. Compatibilidade publish/deploy/download/status mantida. Projetos exigem tipo para evitar ambiguidade API/lib. Download valida SHA e não sobrescreve destino. Delete arquiva; `--yes` permite automação explícita.

`jlsr` e `jls-registry` agora abrem menus com setas/Enter/Esc, cores opcionais, confirmação forte e cache público local gerenciado. [Guia da CLI](CLI.md). `jlsr update` consulta metadados, mas **não baixa nem instala uma atualização**. Não há comando nativo `jls registry` integrado, auto-updater assinado ou distribuição pública da CLI. A instalação atual é um link local do npm.

## 6. APIs hospedadas

Upload real de um arquivo .jls, hash, histórico por projeto e deployment ativo. `READY` significa código armazenado pronto para futura hospedagem, não processo online. `DISABLED` é o estado de disponibilidade no registro. Arquivamento é recuperável.

Runtime: `NOT_CONFIGURED`; desiredState: `STOPPED`; health: `UNKNOWN`; URL/porta/TLS/latência: null. `check` recalcula integridade da fonte persistida. Não há runner ou processo de upload executado. Start/stop/restart retornam `REG_RUNTIME_NOT_CONFIGURED` sem alterar estado ou revisão. Isso foi testado.

Ainda faltam executor isolado, deploy/rollback operacional, fila/locks de operação, proxy, TLS, portas, limites por processo, health HTTP real e reinício após falha. O usuário não tem VPS configurada; executar código arbitrário no processo do registro não é um substituto seguro.

## 7. Bibliotecas

Um .jls por versão, SemVer, nome reservado, propriedade validada, SHA-256, versão imutável, catálogo paginado e download verificável. Catálogo não carrega todos os códigos. Arquivamento/desativação impedem consultas/downloads públicos; o histórico permanece recuperável.

Nomes de biblioteca continuam globais, preservando o contrato anterior; APIs são únicas por proprietário/nome/tipo. Namespace público owner/slug, pacotes multifile, dependências transitivas, bibliotecas privadas e resolução pelo `jls install` ainda não estão integrados. Publicar não valida a semântica de todo código arbitrário com o compilador; há validação de formato, tamanho, nome, caminho e integridade, não certificação de segurança da fonte.

## 8. Criptografia

Reais: derivação de senha scrypt, tokens aleatórios, SHA-256 de tokens/fontes e armazenamento de credencial no cofre Windows. HTTPS obrigatório para CLI remota; produção exige origem HTTPS.

**Não há criptografia de artefatos no banco**. `encryption.enabled` e `encryptionDefault` ficam false. Tentar habilitar retorna `REG_CRYPTO_UNAVAILABLE`. Faltam envelope encryption, Key Manager, rotação e gestão de chaves. Hash não é criptografia; nenhum badge afirma proteção inexistente.

## 9. Settings

Idioma preferido e visibilidade inicial de APIs vêm de `user_settings`. GET/PATCH usado pelos dois clientes. Escrita exige revisão atual; conflito retorna 409 sem sobrescrever. Repetição com mesma chave idempotente devolve resultado sem reaplicar. O site mostra revisão e recebe atualização SSE. A interface da prévia continua em português; registrar en-US não promete tradução completa.

## 10. Realtime

SSE autenticado `/events/stream`, restrito à conta. Evento só é transmitido depois do commit. Sem fonte, token ou dado privado de outra conta no payload. Cursor/replay de até 100 eventos; acima disso exige ressincronização. Heartbeat verifica sessão; revogação encerra conexão. Limites: 200 conexões por instância e buffer controlado.

Site recebe evento, consulta novamente o backend e atualiza projetos/settings. Ao reconectar ou focar a janela, confirma o estado. Falha de rede não é apresentada como estado online verificado. Não há WebSocket nem barramento distribuído.

## 11. Segurança

Autorização por proprietário em todas as operações privadas, escopos de token, CSRF, validação de origem, sessões HttpOnly, expiração/revogação, consultas parametrizadas, nomes reservados, caminhos de entrada sem travessia, cotas de 100 projetos/50 MiB por conta, upload até 512 KiB, corpo JSON até 700 KiB, paginação limitada, timeouts, limite de KDFs concorrentes, rate limiting e cabeçalhos defensivos.

Transações e Idempotency-Key com fingerprint canônico previnem repetição de publicação e escrita. Cliente não repete POST sem garantia de idempotência. Não há execução shell de código do usuário. Rate limiter é por processo/IP, não distribuído; proxy confiável, abuso sofisticado, antivírus de conteúdo, ACL/grupos, verificação de e-mail, recuperação de senha e administração operacional ainda exigem implementação/revisão antes de serviço público.

## 12. Testes

`npm test`: **48 testes aprovados, 0 falhas**, Node.js 24 no Windows. Incluem HTTP/SQLite reais, arquivo .jls, CLI em processo externo, login por dispositivo, Windows Credential Manager, upload/download/hash, propriedade, versões, revisão, idempotência, transições, SSE restrito à conta, revogação, migrações legadas, persistência, teclado/formulários, cache/junctions e análise sintática usando o JLScript real.

Verificação visual local em navegador: login com conta descartável em banco separado; envio de `examples/api.jls` via CLI criou `demonstracao-sync`; comando disable mudou a tela para **Desativada sem reload**. Formulário do site gravou idioma e revisão 2. Evidência local: `artifacts/sincronizacao-terminal.png`. Esse banco de teste fica em `artifacts/browser-backend`, separado de `data/registrer.db`.

Foi encontrada e corrigida falha de fetch no navegador (binding global), que os testes Node não detectavam. Não foram testados provedores OAuth reais, runner inexistente, Linux/macOS, carga de produção ou hospedagem permanente. Testes de formato não significam implementação dessas capacidades.

## 13. Build

`npm run build`: Vite compila React com sucesso para `dist/`. A API Node inicia e atende rotas reais. Os aliases CLI foram instalados e executados. Workflow de CI incluído para testes/build em Windows e Linux; execução remota do CI ainda não foi realizada.

A publicação privada em Sites distribui **somente o frontend estático**. O backend Node/SQLite continua local; publicar o frontend não põe APIs ou logins locais na internet. Não foi alterada a audiência do site.

## 14. Pendências

Não concluídos: hospedagem de APIs, runtime isolado, operação/locks distribuídos, health de aplicação, URLs públicas de APIs, rollback operacional, criptografia de artefatos, ACL/compartilhamento, bibliotecas privadas, multifile/dependências, namespaces públicos por proprietário, integração nativa `jls install`, atualizador assinado/servidor de releases, keyrings fora do Windows, rotação, backups/restauração automatizados, verificação/recuperação por e-mail, observabilidade/retencão operacional e validação externa OAuth/CI/carga.

O próximo passo estrutural é um runner em serviço separado com isolamento real e contrato autenticado, não marcar projetos como RUNNING por um POST. A fonte de estado e o protocolo compartilhado desta entrega podem ser reutilizados sem duplicar estado no terminal ou no site.
