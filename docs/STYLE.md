# Biblioteca oficial `#style`

`#style` cria descrições visuais estruturadas e independentes do backend. Ela não gera CSS. A janela nativa `#ui` V2 resolve estilos por tipo, classe e ID e aplica dimensões, cores, texto, espaçamento, borda, posicionamento e layout básico.

```jls
import #style

va card = style({
    largura: 320,
    altura: "50vh",
    fundo: "#18181b",
    opacidade: 0.95,
    padding: [8, 16],
    layout: "flex",
    hover: { escala: 1.02 },
    transicao: { duracao: 200 ms, easing: "ease-out" }
})
```

Números em propriedades dimensionais representam pixels conceituais. Também são aceitas strings com `px`, `%`, `vw`, `vh`, `rem`, `em` e `pt`, além de `auto`. Espaçamentos aceitam um valor ou listas de um a quatro valores e são normalizados para os quatro lados.

No código novo, prefira medidas tipadas sem aspas: `800px`, `100%`, `100vh`, `2rem` ou `1.5em`. `background("#101010")`, `color("white")`, `fundo("#101010")` e `cor("white")` são formas contextuais equivalentes à sintaxe com `:`.

As propriedades possuem nomes em português e aliases em inglês, como `largura`/`width`, `fundo`/`background` e `opacidade`/`opacity`. O objeto final sempre usa o nome canônico em português.

## Propriedades disponíveis

- Dimensões: `largura`, `altura`, `minLargura`, `maxLargura`, `minAltura`, `maxAltura`.
- Cores: `cor`, `fundo`, `opacidade` (de 0 a 1). Hexadecimal aceita `#RGB`, `#RGBA`, `#RRGGBB` e `#RRGGBBAA`; nomes e funções de cor são armazenados como texto para o renderer.
- Espaçamento: `margem`, `padding` e os quatro lados com sufixos `Topo`, `Direita`, `Baixo` e `Esquerda`. Uma lista segue a ordem topo/direita/baixo/esquerda, como em `[8, 16]`.
- Bordas e texto: `borda`, `bordaCor`, `bordaLargura`, `bordaEstilo`, `raio`, `fonte`, `tamanhoFonte`, `pesoFonte`, `estiloFonte`, `alinhamento`, `decoracao`, `alturaLinha` e `espacamentoLetras`.
- Layout: `layout` aceita `flex`, `grid`, `bloco`/`block`, `inline` e `nenhum`/`none`; `direcao`, `alinhar`, `justificar`, `gap`, `colunas` e `linhas` descrevem as opções.
- Posição: `posicao` aceita estática, relativa, absoluta, fixa ou `sticky`; `topo`, `direita`, `baixo`, `esquerda` e `zIndex` refinam a posição.
- Transformação: `escala`, `rotacao` (número em graus ou texto com `deg`/`rad`), `moverX` e `moverY`.

Os estados `hover`, `foco`, `ativo` e `desabilitado` recebem outro objeto de estilo, validado recursivamente. `sombra` e `sombraTexto` aceitam `{ x, y, blur, spread, cor }`.

```jls
va painel = style({
    layout: "grid",
    colunas: 2,
    gap: 12,
    posicao: "relativa",
    sombra: { x: 0, y: 4, blur: 20, cor: "#00000055" },
    responsivo: {
        celular: { colunas: 1, largura: "100%" },
        desktop: { largura: 1200 }
    }
})
```

`responsivo` permite nomes de breakpoint livres; a interpretação de tamanhos e aplicação de estados pertence ao futuro renderer. Em `transicao`, `duracao` e `delay` recebem número de milissegundos ou uma duração nativa como `200 ms`; `easing` e `propriedade` recebem texto.

O schema é independente do backend. No renderer Win32, `fontStyle`/`estiloFonte`,
`textDecoration`/`decoracao`, `lineHeight`/`alturaLinha`, cores `rgb(...)`, os
quatro lados de padding e `gap` horizontal possuem efeito nativo verificado.
Propriedades que ainda são apenas representadas pelo modelo estão marcadas como
`PARTIAL` ou `UNSUPPORTED` em [UI_COMPATIBILITY.md](UI_COMPATIBILITY.md); sua
presença em um `StyleObject` não deve ser confundida com efeito visual.

## Composição e temas

```jls
va tema = style.tema({ primaria: "#7c3aed", espaco: 8 })
va base = style({ largura: 200, cor: "black" })
va final = style.juntar(base, { largura: 320, raio: "8px" })
```

`style.juntar` não altera os estilos recebidos; propriedades posteriores substituem as anteriores. Temas preservam tokens livres para que renderizadores e componentes decidam como consumi-los.

`style.type("button", {...})`, `style.class("principal", {...})` e `style.id("confirmar", {...})` registram estilos reutilizáveis para a árvore `#ui`. Os aliases PT são `style.tipo` e `style.classe`.

Estilos oferecem `tem(nome)`/`has(name)`, `obter(nome)`/`get(name)` e `objeto()`/`toObject()`. `json.stringify(estilo)` também serializa o modelo normalizado. `app.style({...})` aplica estilos à janela `#ui`; `style=style({...})` ou `estilo=style({...})` aplica estilo direto a um elemento e tem prioridade sobre tipo, classe e ID. Seleção automática de temas ainda não existe.

## Diagnósticos

- `JL801`: propriedade desconhecida, com sugestão quando houver nome próximo.
- `JL802`: valor incompatível, incluindo unidades e intervalos como opacidade de 0 a 1.

O contrato C++ `StyleRenderer` fica separado do modelo. Isso impede acoplamento prematuro com CSS e permite acrescentar renderizadores sem modificar parser, AST ou sintaxe da linguagem.
