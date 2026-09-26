# Conector local WhatsApp da JLScript

## Instalar e iniciar

```powershell
cd whatsapp-connector
npm install
npm start
```

Abra o WhatsApp Web por uma chamada para `POST /web/open`, crie uma sessão com
`POST /sessions` e escaneie o QR Code no terminal. O serviço escuta somente em
`127.0.0.1`; ele não fica exposto na rede.

As credenciais de sessão ficam em `.jls-cache/whatsapp/` e não devem ser
enviadas ao GitHub.
