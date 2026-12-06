# Conector local do WhatsApp

O conector serve aos programas que usam `whatsapp.cliente()`. Para abrir uma conversa com texto preenchido, use `whatsapp.abrirConversa()` ou `whatsapp.openChat()` diretamente no JLScript.

## Iniciar no Windows

Defina um `JLS_WHATSAPP_TOKEN` de pelo menos 24 caracteres no ambiente dos dois terminais. O exemplo gera o token uma vez e inicia o conector como processo filho do terminal que executará o JLScript.

```powershell
$env:JLS_WHATSAPP_TOKEN = [guid]::NewGuid().ToString('N')
Push-Location whatsapp-connector
npm ci
Pop-Location
$ponte = Start-Process -FilePath 'node.exe' -WindowStyle Hidden -PassThru -WorkingDirectory (Resolve-Path whatsapp-connector).Path -ArgumentList 'server.mjs'
$pronta = $null
for ($tentativa = 0; $tentativa -lt 30 -and !$pronta; $tentativa++) {
    if ($ponte.HasExited) { throw 'O conector terminou antes de iniciar.' }
    try { $pronta = Invoke-RestMethod 'http://127.0.0.1:3211/health' -TimeoutSec 1 }
    catch { Start-Sleep -Milliseconds 200 }
}
if (!$pronta.ok) { throw 'O conector não respondeu na porta 3211.' }
jls run examples/libraries/whatsapp_bot.jls
```

Na primeira execução, escaneie o QR no terminal do JLScript. Cada nome de sessão tem suas credenciais em `.jls-cache/whatsapp/`, relativas ao diretório de trabalho do conector. Guarde essa pasta fora do controle de versão. Quando terminar de usar o conector, encerre o processo iniciado pelo exemplo com `Stop-Process -Id $ponte.Id`.

O serviço escuta em `127.0.0.1:3211`. `GET /health` verifica a disponibilidade. As rotas de sessão, eventos, mensagens e renderização de QR usam `Authorization: Bearer <token>`. Para clientes antigos, `/sessions` e `/messages` permanecem disponíveis com esse cabeçalho. Para trocar a porta, configure `JLS_WHATSAPP_PORT` no Node e `JLS_WHATSAPP_URL` no JLScript.

Execute `npm test` para validar a ponte HTTP e o adaptador. O teste usa uma sessão controlada e um QR de teste.
