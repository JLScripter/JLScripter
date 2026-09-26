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
