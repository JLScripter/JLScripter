# JLScript para VS Code

## Modos de execução

- **Executar JLS** (`jls.executar`) inicia o runtime oficial e apresenta a
  saída no canal `JLScript` do painel Output.
- **Executar com JLS AI** (`jls.executarIA`) usa `JLSAIBridge` e apresenta o
  resultado no canal `JLS AI` do painel Output. Esse fluxo não abre o REPL
  `jlsai>` e não simula digitação no terminal.

## Protocolo da execução assistida

```text
VSCodeCommand
  -> ActiveFileContext
  -> JLSAIBridge
  -> jls.exe --no-color run <arquivo absoluto>
  -> stdout/stderr + exit code + diagnósticos JLxxx
  -> EventObserver
  -> OutputChannel "JLS AI"
```

O processo usa `spawn` com `shell: false`; caminhos com espaços são enviados
como argumentos separados. Em caso de diagnóstico e com a assistência ativa, o
bridge chama o protocolo já existente `jls.exe ai ask-b64` para obter uma
explicação, sem implementar outro interpretador.

Ao iniciar uma nova execução JLScript, a extensão encerra o runtime normal
anterior e ignora qualquer saída atrasada dele. Assim, timers ou servidores de
uma execução antiga não contaminam o novo canal `JLScript`.

O contexto enviado inclui caminho, nome, workspace, language ID, seleção,
cursor e diagnósticos do VS Code. Quando o watcher está ativo, são registrados
`FILE_EXECUTION_STARTED`, `FILE_EXECUTION_FINISHED`, `RUNTIME_ERROR` e
`DIAGNOSTIC_FOUND` conforme o resultado.

## Conector de dispositivos

A extensão completa e destaca `#connector`, `#mobile`, USB, TCP,
ADB e Bluetooth. Os snippets `connector.usb`, `connector.ip`, `connector.adb` e
`connector.listar` geram exemplos ligados ao runtime oficial, incluindo timeout
com a duração nativa da JLScript.

Androids com Depuração sem fio usam `connector.adbPair` para parear e
`connector.adb` para conectar. As portas de pareamento e conexão são dinâmicas
e podem ser diferentes. `connector.ip` abre apenas um socket TCP genérico.
