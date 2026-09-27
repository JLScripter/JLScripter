# Estado real das funcionalidades JLScript

Atualizado em 27/09/2026. Esta matriz usa `READY`, `PARTIAL`, `BROKEN`, `PLANNED` e `BLOCKED_EXTERNAL`. Um import ou uma classe existente não contam como prova. `READY` exige caminho público, backend e E2E pelo executável `jls`.

| Feature | Core | Backend | E2E | Status | Observação |
| --- | --- | --- | --- | --- | --- |
| Core lexer/parser/interpreter | PASS | PASS | PASS | READY | Regressão CLI cobre sintaxe PT/EN atual. |
| `#audio` WAV load/edit/save | PASS | PASS | PASS | READY | PCM 8/16/24/32 bits. |
| `#audio` playback | PASS | PASS | PASS | READY | Windows `waveOut`: dispositivo inicializado, 4.000 frames enviados e processo aguardou conclusão. |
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
| `#database` SQLite | PASS | PASS | PASS | READY | Arquivo, CRUD, parâmetros e transações reais. |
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

Esta é a matriz inicial. Cada linha será atualizada somente depois da correção e da execução observável correspondente.
