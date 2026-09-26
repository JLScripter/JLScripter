# Changelog

## v2.3.0 — 2026-08-01

### Adicionado

- Função nativa `api(url)` para GET HTTPS.
- Biblioteca oficial `#watch`, com consulta HTTPS, filtros de texto e retorno estruturado.
- Sintaxe curta para funções: `nome(parametros) { }`.
- Nativos: `titulo`, `mostrarSucesso`, `mostrarAviso`, `mostrarErro`, `carregando`, `progresso`, `pausar`, `confirmar` e `senha`.
- Extensão VS Code 2.3.0 com novos escopos de cores, hover e snippets para API e sintaxe assíncrona.

### Corrigido

- Conversões `int`, `float`, `str` e `bool` reconhecidas pelo parser.
- `watch.api()` reconhecida após o ponto.
- Objetos aceitam vírgula após a última propriedade.

### Em evolução

- Promises reais, `async`, `await`, `then`, `catch` e `finally` ainda não fazem parte do runtime distribuído.
- Métodos HTTP de escrita (`api.post`, `put`, `patch` e `delete`) permanecem planejados.
