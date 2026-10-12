# WhatsApp oficial no JLScript

`#whatsapp` oferece dois caminhos separados: **click-to-chat**, sem token nem API, e um cliente opcional da **Cloud API** para contas autorizadas. A biblioteca não gera QR Code nem automatiza uma sessão de WhatsApp Web.

## Conversa sem API: equivalente a `window.open(wa.me)`

```jls
import #whatsapp

va url = whatsapp.link(telefone: "+55 (11) 99999-9999", texto: "Olá! 🚀")
mostrar(url)
whatsapp.abrir(telefone: "+55 (11) 99999-9999", texto: "Olá! 🚀")

// Inglês: mesmo comportamento, sem implementação duplicada.
// whatsapp.link(phone: "+55 (11) 99999-9999", message: "Hello!")
// whatsapp.open(phone: "+55 (11) 99999-9999", message: "Hello!")
```

- `link/ligacao(phone, message: "")` gera uma URL `https://wa.me/<numero>?text=<texto>`. Não abre aplicativo nem faz requisição HTTP.
- `open/abrir(phone, message: "")` entrega essa URL ao aplicativo/navegador padrão e retorna a URL, ou lança um erro se o sistema não conseguir abri-la.
- Os parâmetros aceitam `phone/telefone/numero` e `message/texto/mensagem`.
- O telefone deve ter DDI, 8 a 15 dígitos e nenhum zero inicial. `+`, espaços, parênteses, ponto e hífen são removidos; o DDI não é adivinhado.
- Texto UTF-8, acentos, quebras de linha e emoji são codificados como `encodeURIComponent`, sem transformar espaço em `+`.

Isso **abre/preenche** uma conversa: não envia a mensagem automaticamente, não anexa arquivos e não confirma entrega. O usuário confirma o envio no WhatsApp. A autenticação do aplicativo continua sendo responsabilidade do próprio WhatsApp; se não houver sessão, o site pode exigir login. A JLScript não cria ou intercepta QR Code.

O teste `tests/modules/whatsapp/whatsapp_link_real.jls` verifica URLs e argumentos reais em PT/EN sem abrir o navegador do usuário. A abertura visual pelo aplicativo padrão é uma verificação manual separada.

`jls run examples/whatsapp_sessoes.jls` é um exemplo executável sem credenciais:
imprime o link. A chamada de abertura está comentada para você decidir quando
abrir o aplicativo e confirmar o envio; não usa métodos de sessão inexistentes.

Referência: [Click-to-chat no Help Center oficial do WhatsApp](https://faq.whatsapp.com/5913398998672934/).

## Cloud API opcional: envio por transporte HTTP

O projeto deve fornecer um token, o **Phone Number ID** e uma versão explícita da API. Exigir a versão evita que uma atualização futura da Graph API altere silenciosamente o comportamento do programa.

```jls
import [#whatsapp, #env]

va cliente = whatsapp.criar({
    token: env.obter("WHATSAPP_TOKEN"),
    phoneNumberId: env.obter("WHATSAPP_PHONE_NUMBER_ID"),
    versao: env.obter("WHATSAPP_API_VERSION"),
    nome: "producao"
})

va resposta = cliente.mensagem.enviar("5511999999999", "Olá pela JLScript")
se (!resposta.ok) {
    mostrar(resposta.status)
    mostrar(resposta.corpo)
}
```

Operações disponíveis em português e inglês:

- `whatsapp.criar/create/configurar/configure/conectar/connect(config)`;
- `cliente.mensagem.enviar` / `cliente.message.send`;
- `enviarImagem/sendImage`, `enviarDocumento/sendDocument`, `enviarAudio/sendAudio`, `enviarVideo/sendVideo` e `enviarTemplate/sendTemplate`;
- `cliente.midia.carregar` / `cliente.media.upload` para upload binário real;
- `cliente.requisitar/request(objetoOuJson)` para payloads oficiais ainda não cobertos por um atalho;
- `whatsapp.listar/list`, `selecionar/select`, `atual/current` e `remover/remove`.

Cada envio devolve a resposta HTTP real com `status`, `ok`, `sucesso`, `corpo`, `cabecalhos`, `tempoMs` e `erro`. `sucesso` indica que houve transporte HTTP; `ok` indica status entre 200 e 299.

Nunca grave o token diretamente no fonte. Carregue-o por variável de ambiente ou arquivo `.env` fora do controle de versão.

### Composição de arquivos e mídia

```jls
import [#file, #whatsapp]

// cliente é uma configuração Cloud API autenticada, não um click-to-chat.
va dados = file.lerBytes("gravacao.mp3")
va midia = cliente.midia.carregar(origem: dados, nomeArquivo: "gravacao.mp3", tipoMime: "audio/mpeg")
va resposta = cliente.mensagem.enviarAudio(destinatario: "5511999999999", origem: { id: midia.id })
mostrar(resposta.ok)

// Também aceita caminho local (usa o backend binário de #file).
// cliente.message.sendAudio(recipient: "5511999999999", source: "gravacao.mp3")
// cliente.message.sendAudio("5511999999999", { data: dados, filename: "gravacao.mp3", mimeType: "audio/mpeg" })
// cliente.message.sendVideo("5511999999999", "video.mp4", "Legenda")
```

`media.upload/midia.carregar(source, filename: "", mimeType: "")` aceita caminho local ou `BYTES`. Para bytes, informe o nome do arquivo; o MIME pode ser inferido pela extensão. Retorna `{id, mimeType/tipoMime, filename/nomeArquivo, size/tamanho}` após uma resposta HTTP 2xx com um ID válido. Upload rejeitado não dispara o envio da mensagem.

Os atalhos de mídia aceitam URL HTTP/HTTPS, `{id}`, caminho local ou `{data/dados, filename/nomeArquivo, mimeType/tipoMime}`. Caminhos/bytes são enviados como `multipart/form-data` a `/media`; a mensagem seguinte referencia o ID retornado. Imagem/vídeo aceitam legenda, documento aceita nome do arquivo e áudio não aceita legenda. Parâmetros usam `recipient/destinatario/para`, `source/origem/midia`, `caption/legenda` e `filename/nomeArquivo`.

Limites implementados conforme a tabela da Cloud API: imagem JPEG/PNG até 5 MiB; áudio AAC/MP4/MP3/AMR/OGG Opus e vídeo MP4/3GPP até 16 MiB; documentos TXT/PDF/Office até 100 MiB. A aceitação final de codecs e arquivos é feita pelo provedor. OGG sem cabeçalho Opus é recusado localmente.

`#audio` manipula WAV PCM e retorna bytes reais por `toBytes/paraBytes`. **WAV não é um formato de áudio aceito pela Cloud API**: renomear `.wav` para `.mp3` ou alterar o MIME não converte o conteúdo. Use um encoder real para exportar um formato aceito antes de enviar. Não existe conversão implícita, simulação de entrega ou carregamento de credenciais automático.

O teste `tests/modules/whatsapp/whatsapp_media_real.jls` envia MP3, PNG, MP4 H.264/AAC e texto a um servidor HTTP local real; verifica multipart, autorização, IDs, preservação exata dos bytes e mensagens PT/EN. Os arquivos de `tests/fixtures/whatsapp` foram produzidos com FFmpeg (sem gravações pessoais). Esse teste **não comprova entrega na Meta**: isso requer conta, token, destinatário autorizado e verificação externa.

Referências primárias: [mídia na coleção oficial da Meta](https://www.postman.com/meta/whatsapp-business-platform/folder/13382743-ecb27be5-4d27-4763-bbee-6a8002c04bf3), [upload de áudio oficial](https://www.postman.com/meta/whatsapp-business-platform/request/2fuw5le/upload-audio).
