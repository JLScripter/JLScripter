# Testes da JLScript

Execute a partir da raiz do projeto com o runtime compilado em `build/jls.exe`:

```powershell
cmake --build build -j 3
ctest --test-dir build --output-on-failure -j 1
```

| Pasta | Conteúdo permanente |
| --- | --- |
| `unit/` | Contratos C++ de parser, valores, memória, segurança e UI |
| `integration/runtime/` | Programas reais, stdin, REPL, arquivos e regressões |
| `integration/packages/`, `integration/ai/`, `integration/editor/` | Integrações específicas |
| `modules/` | Casos por biblioteca oficial e composição entre módulos |
| `e2e/` | Fixtures de linguagem, runtime e compilação |
| `cli/`, `security/`, `manual/` | CLI, proteções e cenários manuais explícitos |
| `fixtures/`, `assets/` | Dados versionados necessários aos testes |
| `helpers/` | Runners e serviços temporários de loopback |
| `editor/` | Extensão VS Code: linguagem, execução, fixtures e Extension Host real |
| `ai/`, `ai-studio/`, `ai-cloud-demo/` | Assistente, provedores e interfaces opcionais |
| `whatsapp/` | Adaptador e ponte HTTP local |
| `registry/` | Backend, autenticação e CLI do Registry |

Todas as suítes mantidas no repositório ficam nesta árvore. Os componentes
continuam com seus próprios comandos `npm test`, apontando para esta pasta;
eles não distribuem os testes dentro dos pacotes de produção.

`integration/runtime/test_core_consistency.py` cobre indices base zero, variaveis,
funcoes/async, condicoes/loops, objetos, imports e erros com execucao real e
assercoes. As suites especificas de collections e strings verificam os contratos
PT/EN e entradas invalidas. A estrutura consolidada foi mantida, sem outra arvore
paralela de testes por categoria.

```powershell
npm --prefix vscode-extension test
powershell -NoProfile -File vscode-extension/scripts/test-smart-runner.ps1 -Language
python -B -m unittest discover -s tests/ai
node --test tests/whatsapp/*.test.mjs
npm --prefix jls-registrer test
```

`tests/build/`, `tests/artifacts/`, qualquer `build/` aninhado e `.jls-cache/`
são saídas geradas ignoradas pelo Git. `artifacts/` na raiz contém logs e
evidências. Não coloque testes permanentes nessas áreas. O antigo ZIP de testes
foi retirado: a fonte mantida é esta árvore.

`test_examples.py` verifica os exemplos oficiais com o frontend real, sem abrir
browser, dispositivos ou servidores. Testes automatizados de WhatsApp usam
loopback ou abertura de URL injetada; nunca a sessão do navegador do usuário.

As antigas suítes exclusivas de `#image`/`#audio` foram retiradas junto dos módulos.
Bytes, BLOB, compressão, anexos, mídia do WhatsApp e o decoder interno da UI
continuam com cobertura própria. Ausência dos módulos removidos também é testada.
