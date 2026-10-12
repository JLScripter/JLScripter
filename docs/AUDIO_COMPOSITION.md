# Composição binária de `#audio` e auditoria da biblioteca padrão

## Responsabilidades e dependências

`src/std/audio/audio_module.cpp` contém as entradas públicas `abrir/open` e
`deBytes/fromBytes`. `src/std/audio/wav_audio.cpp` contém decodificação, corte,
ganho, serialização e os contratos dos métodos do objeto WAV.
`src/std/audio/backend/` cuida somente da reprodução.

O arquivo físico pertence a `#file`; o áudio decodificado pertence a `#audio`.
O ponto de composição é o tipo nativo `BYTES` de `runtime/core/byte_buffer`.
Não há uma cópia do módulo `#file` dentro de `#audio`, conversão implícita para
texto/JSON, import automático de módulos no código do usuário ou segundo
interpretador. `ModuleRegistry` já registra e reutiliza as fábricas oficiais.

```jls
import [#file, #audio]

va original = file.lerBytes(caminho: "tests/assets/audio-pcm-real.wav")
va som = audio.deBytes(dados: original)
som.cortar(inicio: 100 ms, fim: 300 ms)
som.volume(percentual: 80)
file.escreverBytes(caminho: "tests/build/audio-composition/meu-corte.wav", dados: som.paraBytes())
```

```jls
import [#file, #audio]

let original = file.readBytes(path: "tests/assets/audio-pcm-real.wav")
let sound = audio.fromBytes(data: original)
sound.cut(start: 100 ms, end: 300 ms)
sound.volume(percent: 80)
file.writeBytes(path: "tests/build/audio-composition/my-cut.wav", data: sound.toBytes())
```

Ambos os exemplos manipulam as amostras reais do WAV e geram um WAV PCM.
A reprodução requer `som.tocar()` ou `sound.play()` e um dispositivo Windows
disponível; manipular/serializar não abre o dispositivo de saída.

## Contratos PT/EN

| Português | English | Argumentos nomeados |
| --- | --- | --- |
| `audio.abrir` | `audio.open` | `caminho` / `path` |
| `audio.deBytes` | `audio.fromBytes` | `dados` / `data` |
| `som.cortar` | `sound.cut` | `inicio`, `fim` / `start`, `end` |
| `som.volume` | `sound.volume` | `percentual` / `percent` |
| `som.salvar` | `sound.save` | `caminho` / `path` |
| `som.paraBytes` | `sound.toBytes` | Nenhum / none |
| `som.tocar`, `pausar`, `continuar`, `parar` | `sound.play`, `pause`, `resume`, `stop` | Nenhum / none |
| `duracao`, `canais`, `taxa`, `bitsPorAmostra` | `duration`, `channels`, `sampleRate`, `bitsPerSample` | Propriedades |

Os argumentos posicionais existentes continuam funcionando. Os dois idiomas
usam o mesmo `FunctionSpec::bind`, inclusive na rejeição de argumento desconhecido,
duplicado, ausente ou de tipo inválido. Misturar idiomas não cria dois algoritmos.
As durações explícitas (`100 ms`, `2 seconds`) são recomendadas; números simples
de `cut/cortar` continuam significando **segundos**, preservando o contrato anterior.
Uma duração numérica que não cabe em `int64` é rejeitada antes da conversão.

## Formatos e limites reais

- Decodificação/manipulação: WAV RIFF PCM inteiro de 8, 16, 24 ou 32 bits,
  até 8 canais, sample rate entre 1000 e 384000 Hz, dados até 512 MiB.
- Saída de `save/salvar` e `toBytes/paraBytes`: WAV PCM com cabeçalho e padding
  corretos, nunca um WAV renomeado para MP3/AAC.
- Volume: ganho percentual de 0 a 400, saturando as amostras nos limites do PCM.
  É uma edição do buffer; não altera o volume global do Windows.
- Reprodução: backend real `waveOut` no Windows. A disponibilidade compilada do
  backend não significa que um dispositivo físico já foi aberto.
- Não há decoder/encoder MP3/AAC/Opus neste módulo. Esses formatos precisam de
  uma dependência de codec real antes de serem anunciados como suportados.
  As regras de formato de um serviço como WhatsApp são independentes das
  regras de WAV e precisam ser respeitadas na biblioteca desse serviço.

## Regressões e comprovação

Antes da correção, `audio_named_args_regression.jls` falhava no executável real
com `JL013`: `cut(start: ..., end: ...)` exigia somente `inicio` e `fim`.
O binding agora cobre os dois idiomas sem alterar o parser ou a representação
de valores.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tests/modules/audio/run_audio_composition.ps1 -Jls D:\JLScripter\build\jls.exe -ProjectRoot D:\JLScripter
```

O runner cria WAVs físicos determinísticos de 8/16/24/32 bits e verifica
independentemente cada amostra do corte, ganho de 50%, clipping de 400%,
cabeçalhos, padding ímpar, chunk desconhecido, ordem alternativa `data/fmt`,
round-trip em BYTES, arquivos salvos e equivalência PT/EN. Também testa entradas
corrompidas, intervalos inválidos, overflow, tipos e argumentos inválidos.
Não simula um dispositivo de áudio nem abre alto-falantes; os artefatos são
preservados em `tests/build/audio-composition/` para inspeção/uso real.

O mesmo runner executa a regressão de overflow em `#image`, com a imagem PNG
real existente em `tests/assets/jlscript-vscode-real.png`. A checagem de crop
usa subtração após validar os limites, impedindo que `INT_MAX + largura`
ultrapasse a validação e forme iteradores fora do buffer.

**Validação em 07/10/2026:** `audio_file_composition_real` passou no runtime
recompilado. O runner confirmou `AUDIO_COMPOSITION_REAL_OK`,
`AUDIO_NAMED_ARGS_OK`, `IMAGE_CROP_OVERFLOW_OK` e todas as amostras PCM externas.
O teste está registrado no CMake e não depende de FFmpeg ou alto-falantes.

## Auditoria transversal: pendências explícitas

Esta revisão leu o registro de módulos e a superfície extraída das fábricas
reais. Isso não equivale a certificar todos os ambientes, contas externas e
dispositivos físicos. Os seguintes pontos foram identificados para integração:

- `#file`, `#audio`, `#image`, `#crypto`, `#compress`, SQLite BLOB e HTTP já
  compartilham `BYTES`. Novas bibliotecas devem reutilizar esse tipo, não
  serializar binários como texto.
- `#system.file` mantém operações de texto próprias, parcialmente duplicadas
  de `#file`. Qualquer unificação futura precisa preservar contratos existentes
  de retorno e evitar remover a compatibilidade.
- Várias entradas legadas ainda são posicionais: imagem, SQLite, SMTP,
  processos, sockets, CLI, operações de texto/arquivos e matemática. A presença
  de aliases PT/EN não significa que todo método aceita argumentos nomeados.
  Não anunciar `image.resize(width: ...)` ou `database.sqlite(path: ...)`
  sem um contrato implementado e validado.
- Os métodos principais de arquivos, imagem, SQLite, SMTP, processos, TCP,
  UDP, threads, mobile, UI, style, tempo, CSV, XML, log e testes têm pares PT/EN
  ou nomes técnicos neutros. As lacunas de `env.get/set`, `json.validar` e
  `compiler.tokenize/featureStatus` foram corrigidas com aliases compartilhados:
  `obter/definir`, `validate` e `tokenizar/estadoRecurso`.
- Os tokens de `compiler.tokenize/tokenizar` agora incluem os mesmos campos em
  PT/EN. Resultados de `#watch` ainda usam apenas chaves portuguesas; essa
  assimetria permanece identificada, não foi anunciada como resolvida.
- `#watch` faz uma consulta HTTP real, mas não mantém snapshots entre chamadas;
  `alterado` permanece `false` e `mudancas` é uma lista vazia. Não anunciar
  detecção persistente de mudanças sem implementar e testar esse estado.
- `#thread.wait(number)` usa milissegundos, enquanto `audio.cut(number, number)`
  usa segundos. Durações tipadas evitam a ambiguidade; uma padronização futura
  deve ser versionada para não mudar silenciosamente programas existentes.
- Conexão Android/ADB, reprodução física Windows, SMTP autenticado e entrega
  WhatsApp exigem validação no equipamento/conta de destino. Um servidor local
  comprova transporte e payload, não comprova entrega ao serviço externo.

Nenhuma biblioteca foi removida, nenhum resultado de hardware foi fabricado,
e nenhum formato comprimido foi anunciado apenas porque uma extensão de arquivo
foi aceita.
