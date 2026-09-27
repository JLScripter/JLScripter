# Compatibilidade de `#ui` e `#style`

Status: **Nativo** (controle/comportamento Win32 real), **Mapeado** (semântica visual própria), **Parcial** ou **Planejado**.

| Área | Status | Observação |
|---|---|---|
| Árvore declarativa e containers semânticos | Mapeado | layout hierárquico próprio, sem DOM de navegador |
| Texto, títulos, negrito, itálico, sublinhado, riscado e código | Nativo/Mapeado | fontes Win32 reais; sem motor tipográfico HTML |
| Input, textarea, button, checkbox, radio, switch e select | Nativo | controles Windows e estados disabled/checked/readonly |
| `optgroup` | Parcial | opções são achatadas no select nativo |
| Progress e meter | Nativo/Mapeado | faixa e valor reais via Common Controls |
| Details e dialog | Parcial | estado aberto/fechado real na criação; sem interação automática |
| Listas e tabelas | Mapeado | estrutura validada e layout próprio |
| Cascata type/class/id/inline | Mapeado | precedência determinística; não é cascata CSS completa |
| px, %, vw, vh, rem e em | Nativo | valores tipados e resolvidos pela viewport |
| fluxo vertical, row, margem, padding, gap e posição | Nativo | engine própria |
| Grid, wrap, overflow e scroll avançado | Planejado | ainda não implementados |
| hover, focus, active, eventos e binding | Planejado | parser não promete comportamento inexistente |
| animações, transitions e transforms completos | Planejado | ainda não implementados |
| imagem, vídeo, áudio, Canvas e SVG | Planejado | exigem subsistemas próprios |
| acessibilidade | Parcial | label nativo básico, role/descrição ainda sem UI Automation completa |
| renderer Web/Android/iOS | Planejado | somente Win32 estável |

A meta é ampliar esta matriz em etapas testáveis. Um nome aceito pelo parser não deve ser tratado como equivalência completa ao HTML/CSS quando o backend ainda não tiver semântica correspondente.

## Elementos públicos

| Elementos | Parser/árvore | Backend Win32 | Status real |
|---|---|---|---|
| `button`, `input`, `textarea`, `checkbox`, `radio`, `switch`, `select` | Sim | controle nativo | SUPPORTED |
| `progress`, `meter`, `hr`, `separator` | Sim | Common Controls/STATIC | SUPPORTED |
| títulos e texto semântico | Sim | STATIC + fonte nativa | SUPPORTED |
| containers, listas e tabelas | Sim | engine de layout; alguns containers ganham STATIC visual | PARTIAL |
| `optgroup` | Sim | opções achatadas no controle | PARTIAL |
| `details`, `dialog` | Sim | estado inicial aberto/fechado | PARTIAL |
| `link`/`a` | Sim | texto sublinhado, sem navegação | PARTIAL |
| `badge`, `tooltip`, `loading` | Sim | apresentação estática | PARTIAL |
| `img`, `audio`, `video`, Canvas/SVG | Não | ausente | UNSUPPORTED |

## Propriedades de estilo no renderer Win32

| Grupo | Resultado no backend | Status real |
|---|---|---|
| `width/height`, mínimos e máximos | cálculo e aplicação de caixa | SUPPORTED |
| `margin`, `padding` e lados | cálculo por lado, inclusive no root | SUPPORTED |
| `background`, `color` | hex, nomes básicos e `rgb/rgba` visual | SUPPORTED |
| `fontFamily`, `fontSize`, `fontWeight`, `fontStyle` | fonte Win32 real | SUPPORTED |
| `textAlign`, `textDecoration`, `lineHeight` | esquerda/centro/direita, underline/strike e altura | SUPPORTED |
| `borderWidth`, `borderColor`, `borderRadius` | completos em button owner-draw; básicos nos demais | PARTIAL |
| `display:none`, fluxo vertical, row/flexDirection, alignItems, gap | layout próprio | PARTIAL |
| `position`, offsets e `zIndex` | static/relative/absolute/fixed; sticky não possui comportamento próprio | PARTIAL |
| `opacity` | janela raiz somente | PARTIAL |
| estado `disabled` | controle nativo e sobreposição de estilo | SUPPORTED |
| `letterSpacing`, `flex`, `justifyContent`, grid rows/columns | modelo validado, sem resultado visual completo | PARTIAL |
| `hover`, `focus`, `active`, `checked`, `selected` em style | sem máquina de estados visual | UNSUPPORTED |
| `transition`, scale/rotate/translate | sem compositor/animação | UNSUPPORTED |
| shadow/textShadow, responsive/theme automático | sem aplicação no renderer | UNSUPPORTED |
| overflow, cursor, blur, brightness e gradients | não pertencem ao schema público atual | UNSUPPORTED |

`SUPPORTED` nesta tabela significa efeito visual verificado pelo caminho público.
`PARTIAL` indica que o modelo ou parte do comportamento existe, mas não possui
paridade completa. `UNSUPPORTED` nunca deve ser anunciado como equivalente a CSS.
