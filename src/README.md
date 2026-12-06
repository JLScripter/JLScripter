# Código-fonte da JLScript

A raiz contém somente o ponto de entrada `main.cpp` e as áreas do produto.
Os includes internos usam caminhos a partir de `src/`, por exemplo
`frontend/ast/ast.hpp` e `runtime/core/value.hpp`. Os targets CMake e os
consumidores C++ precisam adicionar `src/` ao seu include path.

O runtime usa **C++17**, definido no `CMakeLists.txt`. O VS Code consome
`build/compile_commands.json` para usar o compilador, includes, macros e padrão
reais de cada arquivo. A configuração de fallback fica em
`.vscode/c_cpp_properties.json`, também com `c++17`; não use C++20 para analisar
este `src`, pois `filesystem::path::u8string()` tem outro tipo nesse padrão.
Não é necessário nem correto desativar os diagnósticos para esconder essa diferença.

```powershell
cmake -S . -B build -D CMAKE_EXPORT_COMPILE_COMMANDS=ON -D JLS_WARNINGS_AS_ERRORS=ON
cmake --build build --clean-first --parallel 4
python tests/integration/editor/audit_cpp_config.py --build build --headers
```

Use uma única execução de CMake/Ninja por pasta de build. `--parallel` controla
os jobs dentro dela; outra instância de Ninja, mesmo para consulta, pode disputar
o log de dependências. Espere o processo terminar antes de iniciar outra execução.

O CMake exporta a base de comandos por padrão com Ninja/Makefiles. O teste
`cpp_editor_configuration` verifica alinhamento com o editor, registro de todos
os `.cpp` do runtime e o contrato UTF-8 de filesystem. A opção `--headers`
compila cada header isoladamente com as opções reais do build.
O C++ emitido pelo backend standalone tem suas próprias opções de compilação;
essa configuração refere-se ao código interno do runtime.

| Pasta | Responsabilidade |
| --- | --- |
| `application/` | CLI/REPL, assistência IA, comandos de desenvolvimento e atualização |
| `frontend/` | Lexer, tokens, parser e AST da linguagem |
| `runtime/` | Valores, escopos, funções, interpretador, execução, módulos e tempo |
| `compiler/` | Emissão C++ e compilação/verificação de bytecode JLScript |
| `std/` | Implementações e adaptadores das bibliotecas oficiais |
| `network/` | Cliente HTTP e servidor HTTP compartilhados pelas bibliotecas |
| `platform/` | Processos externos e integração específica do sistema operacional |
| `tooling/` | Build de aplicações, pacotes e Language Development Kit |
| `diagnostics/` | Códigos de erro, exceções tipadas e apresentação de diagnósticos |
| `selfhost/` | Ferramentas internas escritas em JLScript |

Para a árvore completa, dependências, classes afetadas e decisões da
reorganização, consulte [SOURCE_LAYOUT.md](../docs/SOURCE_LAYOUT.md).

Não coloque backups, executáveis, DLLs ou cópias de teste nesta árvore.
Regressões pertencem a `tests/`; build CMake a `build/`; saídas auxiliares a
`artifacts/`. O registro de bibliotecas é
`runtime/modules/official_modules.cpp`, não uma segunda lista em outro módulo.
