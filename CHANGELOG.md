# Changelog

## Correcao do nucleo — 2026-11-12 (checkout 3.2.0)

- **Migracao necessaria:** indices de listas/texto, buscas e callbacks padronizados
  em base zero. Removida a ambiguidade entre 0 e 1; fim exclusivo e insercao ao
  final usam tamanho. [Guia de migracao](docs/migration/zero-based-indices.md).
- Controle de fluxo invalido rejeitado no parser, sem encerrar o processo nativo;
  switch usa default como fallback e consome seu proprio break.
- Imports repetidos do mesmo modulo sao idempotentes; colisao de nomes, ciclos e
  arquivos ausentes preservam diagnosticos especificos. `#file` continua deprecated.
- Variaveis `va/let/ins`, escopos, retorno, async e freeze mantem os contratos
  existentes. [Semantica verificada](docs/language/core-semantics.md).

## v3.2.0 — 2026-10-07

### Versão oficial do projeto

- CLI, terminal, recursos Windows, extensão e metadados de distribuição alinhados
  em `3.2.0`, build `146`, canal `stable`, tag prevista `v3.2.0`.
- Fonte da versão permanece `installer/version.json`; não existe outra versão
  hardcoded no runtime. Testes verificam a coerência com os componentes derivados.

### Integrações já implementadas

- Organização do `src` por responsabilidade, ModuleRegistry e contratos nativos.
- `return`/`retorne`, imports `as`/`como`, composição binária `#file`/`#audio`,
  validações de crop e de timeout e metadados PT/EN do compiler.
- WhatsApp clique-para-conversa sem API, preservando Cloud API e transporte de mídia.
- Catálogo da JLS AI e IntelliSense sincronizados com as fábricas reais.

### Pacotes/providers — integração local de 2026-10-12

- PackageManager persistente compartilhado por CLI/REPL, registry local/HTTPS,
  SemVer, dependências, cache verificado, `jls.json` e `jls.lock`.
- Instalação/remoção com confirmação, dry-run, trava, staging, rollback e
  recuperação de transação interrompida; diagnósticos JL870–JL882.
- Corrigida confirmação interativa Windows travada após `y` + ENTER: modo
  de entrada separado do REPL, leitura Unicode e regressão ConPTY real.
- `#database` com conexão universal e métodos PT/EN compartilhados; SQLite
  preservado e PostgreSQL real via pacote libpq Windows x64.
- Imports externos e build Windows validam e incluem as dependências instaladas.
- Runtime e extensão locais atualizados e executados; publicação pública e
  regeneração do instalador são etapas separadas. Drivers adicionais e pool
  permanecem pendentes. [Entrega verificada](docs/PACKAGE_MANAGER_DELIVERY_2026-10-12.md).

### Limites e distribuição da release

- O prompt mestre de evolução é um roadmap incremental, não uma lista de
  funcionalidades já concluídas. Node Bridge genérica, WhatsApp Web opcional,
  codecs multimídia adicionais e outros itens pendentes não são anunciados como READY.
- Artefatos locais e publicação são etapas separadas. Nenhum push, tag remoto,
  release pública ou publicação de fonte privado foi autorizado nesta atualização.
- Assinatura oficial, validação de instalação em Windows limpo e builds de
  outras plataformas continuam sujeitos aos gates de release existentes.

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
