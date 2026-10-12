# Estado real das funcionalidades JLScript

Atualizado em 28/09/2026. Esta matriz usa `READY`, `PARTIAL`, `BROKEN`, `PLANNED` e `BLOCKED_EXTERNAL`. Um import ou uma classe existente não contam como prova. `READY` exige caminho público, backend e E2E pelo executável `jls`.

Complemento verificado em 07/10/2026: composição binária `#file`/`#audio`,
retorno PT/EN, clique-para-conversa WhatsApp e upload/transporte de mídia local.
Build e 95 CTests passaram; a extensão instalada passou 20 cenários no VS Code.
Consulte [a auditoria de integração](STDLIB_INTEGRATION_2026-10-07.md) para
evidências, arquivos afetados e limites. As linhas históricas abaixo não
certificam novamente hardware, serviços externos ou paridade completa.

Complemento verificado em 12/10/2026: PackageManager persistente, imports de
pacotes e provider PostgreSQL real integrado a `#database`. O runtime instalado
passou SQL/transações e build/execução de aplicação Windows com o provider.
A regressão ampla aprovou 98 CTests selecionados; 10 testes físicos/visuais não
foram reexecutados nesta entrega. A validação final de pacotes/banco aprovou
4 CTests (incluindo 22 casos de pacotes), e a extensão instalada passou 20
cenários no Extension Host. Veja [a entrega e seus limites](PACKAGE_MANAGER_DELIVERY_2026-10-12.md).

| Feature | Core | Backend | E2E | Status | Observação |
| --- | --- | --- | --- | --- | --- |
| Core lexer/parser/interpreter | PASS | PASS | PASS | READY | Regressão CLI cobre sintaxe PT/EN atual. |
| `#audio` WAV load/edit/save | PASS | PASS | PASS | READY | PCM 8/16/24/32 bits; `audio.test.jls` abre um WAV real versionado e funciona diretamente pelo `jls run`. |
| `#audio` playback | PASS | PASS | PASS | READY | Windows `waveOut`: teste direto enviou 6.615 frames; E2E dedicado enviou 4.000 frames e aguardou a conclusão. |
| `#audio` MP3 | - | FAIL | FAIL | PLANNED | Nenhum decoder real integrado; não anunciado. |
| `#api` cliente HTTP/HTTPS | PASS | PASS | PASS | READY | WinHTTP no Windows. |
| `#api` servidor localhost | PASS | PASS | PASS | READY | Sockets reais, rotas, corpo, status e shutdown. |
| `#ui` Windows core | PASS | PASS | PASS | READY | Janela, event loop, resize, fechamento e controles Win32 exercitados. |
| `#ui` componentes declarados | PASS | PARTIAL | PARTIAL | PARTIAL | Elementos sem controle Win32 próprio são mapeados para texto/layout; links e details ainda não possuem interação completa. |
| `#ui` Android/iOS/TV | - | FAIL | FAIL | PLANNED | Os nomes atuais são presets de viewport, não backends. |
| `#style` modelo/validação | PASS | PASS | PASS | READY | Objeto normalizado, aliases PT/EN, composição e validações reais. |
| `#style` renderer Win32 | PASS | PARTIAL | PASS | PARTIAL | Dimensões, lados de padding/margem, cores hex/rgb, fonte, line-height, gap, posição e estado disabled são visuais; consulte a matriz detalhada. |
| `#style` paridade CSS completa | PASS | PARTIAL | FAIL | PARTIAL | Grid, transições, transforms, sombras, responsividade e estados interativos ainda não são renderizados. |
| `#compiler`/`#compilador` MiniLang | PASS | PASS | PASS | READY | Lexer, parser, AST, bytecode e VM para a fatia atual. |
| `#compiler` linguagem completa | PARTIAL | PARTIAL | PARTIAL | PARTIAL | Arrays, loops, classes, nativas, JIT e LSP continuam fora da fatia atual. |
| `#connector` TCP | PASS | PASS | PASS | READY | Loopback, timeout e recusa reais. |
| `#connector` ADB | PASS | PASS | PARTIAL | BLOCKED_EXTERNAL | E2E físico exige Android/ADB autorizado. |
| `#connector` USB | PASS | PASS | PARTIAL | BLOCKED_EXTERNAL | Usa transporte ADB; exige hardware autorizado. |
| `#connector` Bluetooth | PASS | PARTIAL | PARTIAL | BLOCKED_EXTERNAL | Descoberta depende de adaptador/dispositivo disponível. |
| `#mobile` Android | PASS | PASS | PARTIAL | BLOCKED_EXTERNAL | Consultas reais existem; sem aparelho conectado nesta auditoria. |
| `#database` SQLite | PASS | PASS | PASS | READY | Arquivo real, CRUD, parâmetros, transações, cleanup idempotente e diagnóstico JL860. |
| Pacotes/providers persistentes | PASS | PASS | PASS | READY | CLI/REPL, registry local/HTTPS, lock, cache, confirmação, rollback, imports e build Windows reais. |
| `#database` PostgreSQL Windows x64 | PASS | PASS | PASS | READY | libpq instalado por pacote; SQL parametrizado, commit/rollback, aplicativo empacotado e remoção exercitados. |
| Drivers MySQL/MariaDB/SQL Server | PARTIAL | - | - | PLANNED | Contrato comum existe; adaptadores/pacotes ainda não implementados. Não anunciados como disponíveis. |
| `#net` TCP/UDP/DNS | PASS | PASS | PASS | READY | Sockets localhost reais. |
| `#process` | PASS | PASS | PASS | READY | Subprocesso, saída, espera e encerramento reais. |
| `#watch` consulta HTTPS | PASS | PASS | PASS | READY | O módulo atual monitora URLs; não é hot reload de fonte. |
| `#watch` hot reload de `.jls` | - | FAIL | FAIL | PLANNED | Não faz parte da API pública atual; não será fingido nesta auditoria. |
| `#thread` | PASS | PASS | PASS | READY | Interpretadores isolados; auditoria de lifetime continua. |
| `#whatsapp` Cloud API transporte | PASS | PASS | PASS | READY | Endpoint, Bearer e payload validados contra servidor HTTP real. |
| `#whatsapp` entrega externa | PASS | PASS | PARTIAL | BLOCKED_EXTERNAL | Exige token, Phone Number ID e conta Meta autorizada. |
| `#file`, `#env`, `#log`, `#csv` | PASS | PASS | PASS | READY | Arquivos e ambiente reais. |
| `#json`, `#math`, `#system` | PASS | PASS | PASS | READY | Casos públicos atuais; edge cases serão ampliados. |
| `#crypto`, `#compress`, `#xml` | PASS | PASS | PASS | READY | Criptografia/arquivos reais e testes de segurança. |
| `#email` SMTP local | PASS | PASS | PASS | READY | Protocolo real com servidor local; provedor externo depende de credenciais. |
| `#image` PNG/JPEG/BMP | PASS | PASS | PASS | READY | Decode, transformação, encode e reabertura reais. |
| `#test`, `#cli` | PASS | PASS | PASS | READY | Runner e aplicação CLI reais. |
| Aliases PT/EN das bibliotecas estabilizadas | PASS | PASS | PASS | READY | Um único callback/backend por operação; E2E cobre file/env/csv/database/process/thread/math/crypto/XML. |

## Validação histórica da auditoria de 28/09/2026

- build incremental: compilado com sucesso;
- build limpo: `Release` + `JLS_WARNINGS_AS_ERRORS=ON`, 120 etapas compiladas;
- runtime/CLI: **86/86** testes CTest aprovados; o build limpo anterior aprovou 85/85 e a regressão posterior acrescentou o diagnóstico SQLite JL860;
- JLS AI: **83/83** testes Python aprovados, incluindo sincronismo dos catálogos;
- extensão VS Code: suíte Node aprovada, incluindo execução, cancelamento, JLS AI, sintaxe e paridade PT/EN do IntelliSense;
- executável do projeto e instalação local atualizados a partir do build limpo, com SHA-256 idêntico.

Cada status acima descreve somente a fatia comprovada. Recursos dependentes de aparelho, credencial ou backend ainda inexistente permanecem `BLOCKED_EXTERNAL`, `PARTIAL` ou `PLANNED`.
