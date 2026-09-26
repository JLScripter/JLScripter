# Auditoria das bibliotecas oficiais — 20/09/2026

Esta auditoria compara os 25 nomes de `src/modules/module_resolver.cpp` com os módulos carregados pelo interpretador e o catálogo `JLS_AI/data/libraries.json`. No Windows, a compilação Release com `JLS_WARNINGS_AS_ERRORS=ON` e a suíte CTest terminaram com **58/58 testes aprovados**. A JLS AI passou **82/82 testes** e a extensão VS Code passou sua suíte Node.

O teste de importação `tests/official-libraries-smoke.test.jls` cobre todos os 26 módulos. Importar não basta: as verificações funcionais abaixo exercitam arquivos, rede, subprocessos, formatos reais e a janela Win32 de `#ui`.

| Bibliotecas | Operação realmente verificada |
| --- | --- |
| `#math`, `#json`, `#system` | Cálculos, parse/stringify e consultas da plataforma. |
| `#api`, `#watch` | Servidor HTTP local em CTest e requisições HTTPS reais a `example.com` com resposta 200. |
| `#file`, `#env`, `#log`, `#csv` | Leitura/escrita/movimentação de arquivos e pastas, `.env`, log em arquivo e CSV com aspas/UTF-8. |
| `#database` | SQLite real com arquivo, parâmetros, consultas e transações. |
| `#crypto` | Hashes, Base64, HMAC, UUID, números aleatórios e AES-GCM com autenticação. |
| `#compress`, `#xml` | ZIP/GZIP reais; XML parse/salvar/ler, bloqueio de Zip Slip e XXE. |
| `#process`, `#net`, `#thread` | Subprocesso real, TCP/UDP/DNS/loopback e callbacks isolados concorrentes. |
| `#test`, `#cli` | Runner `jls test` e aplicação CLI com flags, ajuda e versão. |
| `#email` | Entrega SMTP a servidor local, com HTML e anexo de imagem binária real; mensagem MIME preservada. |
| `#image`, `#audio` | Arquivos reais PNG/JPEG/BMP e WAV, transformações/recorte e saída reaberta/verificada. |
| `#connector` | TCP real, descoberta Bluetooth e validações de ADB/pareamento/erros. |
| `#mobile` | Rejeição correta de TCP genérico; consulta de dados de um Android físico requer aparelho conectado/autorizado. |
| `#whatsapp` | Importação e sessão vazia; envio/QR depende de conector e autenticação de uma conta real. |
| `#style` | Objeto estruturado, aliases, estados, responsividade, composição, temas, JSON, bytecode e erros JL801/JL802. |
| `#ui` | UI declarativa V2, atributos dinâmicos, elementos estruturais/formulários/tabelas, medidas tipadas, cascata tipo/classe/ID, layout hierárquico e controles Win32 reais. |

Artefatos de operações reais ficam em `tests/artifacts/library-audit/`: `email-real-com-imagem.eml`, `imagem-real-transformada.jpg` e `audio-real-recortado.wav`.

## Limites honestos

`#mobile` e o envio de `#whatsapp` **não foram comprovados ponta a ponta** nesta máquina sem autorização de aparelho/conta. O teste físico `connector_adb_devices_real` retornou `[]`, mas o daemon ADB manteve o processo de captura aberto; por isso é opt-in via `-DJLS_ENABLE_PHYSICAL_ADB_TESTS=ON` e tem timeout de 20 s. A suíte padrão não depende desse hardware e não deve ser interpretada como prova de conexão celular.

`#style` cria, compõe, inspeciona e serializa estilos; `#ui` V2 aplica a cascata tipo -> classe -> ID -> estilo direto ao backend Win32. O backend cobre o conjunto documentado em `docs/UI.md`; ele não deve ser anunciado como navegador ou implementação completa de HTML/CSS. `jls compile` preserva as instruções em `.jlb`; não há executor de bytecode nesta versão. `jls build` rejeita programas com bibliotecas nativas em vez de gerar um executável incompleto.

Comandos de reprodução no checkout:

```powershell
cmake -S . -B tests/style-build -G Ninja -DCMAKE_BUILD_TYPE=Release -DJLS_WARNINGS_AS_ERRORS=ON
cmake --build tests/style-build -j 4
ctest --test-dir tests/style-build --output-on-failure -j 4
python -m unittest discover -s JLS_AI/tests
Push-Location vscode-extension; npm test; Pop-Location
```
