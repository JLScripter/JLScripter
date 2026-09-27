# API HTTP no JLScript

`#api` reúne servidor HTTP embutido e cliente HTTP/HTTPS. O servidor segue uma API próxima de Express, preservando aliases em português e inglês.

## Servidor

```jls
import #api

va app = api.criar(3000)

app.get("/usuarios/:id", func(req, res) {
    res.status(200)
    res.json({
        id: req.param("id"),
        busca: req.query("busca"),
        agente: req.header("User-Agent")
    })
})

app.post("/usuarios", func(req, res) {
    res.status(201)
    res.json({recebido: req.body()})
})

app.iniciar()
```

Fábricas equivalentes: `api.criar`, `api.create`, `api.servidor`, `api.server`, `api.criarApi` e `api.criarServidor`.

Rotas: `get/pegar`, `post/postar`, `put/atualizar`, `patch/modificar` e `delete/remover`. O objeto de requisição oferece `method/metodo`, `path/caminho`, `url/originalUrl`, `body/corpo`, `header/cabecalho`, `param/parametro` e `query/consulta`. A resposta oferece `status`, `send/enviar`, `json` e `header/cabecalho`.

O servidor escuta em `127.0.0.1`, limita corpos e respostas a 16 MiB e encerra com `app.parar()`/`app.stop()` ou `Ctrl+C`. Para expor uma aplicação na rede, use um proxy reverso com TLS e controles de acesso.

## Cliente

```jls
import #api

va resposta = api.requisitar(
    "POST",
    "https://servico.exemplo/usuarios",
    {nome: "Lucas"},
    {Authorization: "Bearer token"}
)

se (resposta.ok) {
    mostrar(resposta.corpo)
} senao {
    mostrar(resposta.status)
    mostrar(resposta.erro)
}
```

O resultado contém `ok` (HTTP 2xx), `sucesso` (transporte concluído), `status`, `corpo/conteudo`, `cabecalhos`, `tempoMs`, `bytes` e `erro`.
