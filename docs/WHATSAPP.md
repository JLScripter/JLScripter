# WhatsApp oficial no JLScript

`#whatsapp` usa a API HTTP oficial configurada pelo projeto. A biblioteca não abre navegador, não produz QR Code e não automatiza WhatsApp Web.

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
- `enviarImagem/sendImage`, `enviarDocumento/sendDocument` e `enviarTemplate/sendTemplate`;
- `cliente.requisitar/request(objetoOuJson)` para payloads oficiais ainda não cobertos por um atalho;
- `whatsapp.listar/list`, `selecionar/select`, `atual/current` e `remover/remove`.

Cada envio devolve a resposta HTTP real com `status`, `ok`, `sucesso`, `corpo`, `cabecalhos`, `tempoMs` e `erro`. `sucesso` indica que houve transporte HTTP; `ok` indica status entre 200 e 299.

Nunca grave o token diretamente no fonte. Carregue-o por variável de ambiente ou arquivo `.env` fora do controle de versão.
