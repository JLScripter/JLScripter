# Arquivos GGUF locais

Você pode colocar arquivos `.gguf` nesta pasta. Eles não entram no Git, no
instalador ou no VSIX. Um GGUF contém os pesos do modelo; ele é aberto pelo
`llama-server`, não executado como programa.

Selecione um arquivo existente:

```text
jls ai gguf chat "D:/modelos/conversa.gguf"
jls ai gguf code "D:/modelos/codigo.gguf"
jls ai gguf agent "D:/modelos/agente.gguf"
jls ai gguf engine "C:/ferramentas/llama-server.exe"
jls ai gguf
```

Ou configure o `.env` ativo, obtido por `jls ai env`. Caminhos relativos são
resolvidos a partir da pasta desse `.env`, por exemplo `models/conversa.gguf`
quando ele está em `JLS_AI/.env`. Caminhos absolutos e URLs `file:///` também são
aceitos. Se CODE/AGENT estiverem vazios, usam o arquivo de CHAT.

A instalação local de desenvolvimento já foi testada com o SmolLM2 360M existente
nos Downloads e com o runtime CPU do llama.cpp. Esse é um modelo pequeno de
conversação; sua qualidade em código não equivale à dos modelos maiores da API.
