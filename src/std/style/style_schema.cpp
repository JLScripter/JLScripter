#include "std/style/style_schema.hpp"

#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <limits>
#include <regex>
#include <stdexcept>
#include <unordered_map>

namespace {
    using Kind = StyleSchema::Kind;
    using Entry = std::pair < std::string,
    Kind >;

    const std::unordered_map < std::string,
    Entry > & properties() {
        static const std::unordered_map < std::string,
        Entry > values = {
            {
                "negrito",
                {
                    "negrito",
                    Kind::Boolean
                }
            },
            {
                "bold",
                {
                    "negrito",
                    Kind::Boolean
                }
            },
            {
                "italico",
                {
                    "italico",
                    Kind::Boolean
                }
            },
            {
                "italic",
                {
                    "italico",
                    Kind::Boolean
                }
            },
            {
                "sublinhado",
                {
                    "sublinhado",
                    Kind::Boolean
                }
            },
            {
                "underline",
                {
                    "sublinhado",
                    Kind::Boolean
                }
            },
            {
                "largura",
                {
                    "largura",
                    Kind::Dimension
                }
            },
            {
                "width",
                {
                    "largura",
                    Kind::Dimension
                }
            },
            {
                "altura",
                {
                    "altura",
                    Kind::Dimension
                }
            },
            {
                "height",
                {
                    "altura",
                    Kind::Dimension
                }
            },
            {
                "minLargura",
                {
                    "minLargura",
                    Kind::Dimension
                }
            },
            {
                "larguraMinima",
                {
                    "minLargura",
                    Kind::Dimension
                }
            },
            {
                "minWidth",
                {
                    "minLargura",
                    Kind::Dimension
                }
            },
            {
                "maxLargura",
                {
                    "maxLargura",
                    Kind::Dimension
                }
            },
            {
                "larguraMaxima",
                {
                    "maxLargura",
                    Kind::Dimension
                }
            },
            {
                "maxWidth",
                {
                    "maxLargura",
                    Kind::Dimension
                }
            },
            {
                "minAltura",
                {
                    "minAltura",
                    Kind::Dimension
                }
            },
            {
                "alturaMinima",
                {
                    "minAltura",
                    Kind::Dimension
                }
            },
            {
                "minHeight",
                {
                    "minAltura",
                    Kind::Dimension
                }
            },
            {
                "maxAltura",
                {
                    "maxAltura",
                    Kind::Dimension
                }
            },
            {
                "alturaMaxima",
                {
                    "maxAltura",
                    Kind::Dimension
                }
            },
            {
                "maxHeight",
                {
                    "maxAltura",
                    Kind::Dimension
                }
            },
            {
                "cor",
                {
                    "cor",
                    Kind::Color
                }
            },
            {
                "color",
                {
                    "cor",
                    Kind::Color
                }
            },
            {
                "fundo",
                {
                    "fundo",
                    Kind::Color
                }
            },
            {
                "background",
                {
                    "fundo",
                    Kind::Color
                }
            },
            {
                "opacidade",
                {
                    "opacidade",
                    Kind::Opacity
                }
            },
            {
                "opacity",
                {
                    "opacidade",
                    Kind::Opacity
                }
            },
            {
                "margem",
                {
                    "margem",
                    Kind::Spacing
                }
            },
            {
                "margin",
                {
                    "margem",
                    Kind::Spacing
                }
            },
            {
                "padding",
                {
                    "padding",
                    Kind::Spacing
                }
            },
            {
                "preenchimento",
                {
                    "padding",
                    Kind::Spacing
                }
            },
            {
                "margemTopo",
                {
                    "margemTopo",
                    Kind::Dimension
                }
            },
            {
                "marginTop",
                {
                    "margemTopo",
                    Kind::Dimension
                }
            },
            {
                "margemDireita",
                {
                    "margemDireita",
                    Kind::Dimension
                }
            },
            {
                "marginRight",
                {
                    "margemDireita",
                    Kind::Dimension
                }
            },
            {
                "margemBaixo",
                {
                    "margemBaixo",
                    Kind::Dimension
                }
            },
            {
                "marginBottom",
                {
                    "margemBaixo",
                    Kind::Dimension
                }
            },
            {
                "margemEsquerda",
                {
                    "margemEsquerda",
                    Kind::Dimension
                }
            },
            {
                "marginLeft",
                {
                    "margemEsquerda",
                    Kind::Dimension
                }
            },
            {
                "paddingTopo",
                {
                    "paddingTopo",
                    Kind::Dimension
                }
            },
            {
                "paddingTop",
                {
                    "paddingTopo",
                    Kind::Dimension
                }
            },
            {
                "paddingDireita",
                {
                    "paddingDireita",
                    Kind::Dimension
                }
            },
            {
                "paddingRight",
                {
                    "paddingDireita",
                    Kind::Dimension
                }
            },
            {
                "paddingBaixo",
                {
                    "paddingBaixo",
                    Kind::Dimension
                }
            },
            {
                "paddingBottom",
                {
                    "paddingBaixo",
                    Kind::Dimension
                }
            },
            {
                "paddingEsquerda",
                {
                    "paddingEsquerda",
                    Kind::Dimension
                }
            },
            {
                "paddingLeft",
                {
                    "paddingEsquerda",
                    Kind::Dimension
                }
            },
            {
                "borda",
                {
                    "borda",
                    Kind::Generic
                }
            },
            {
                "border",
                {
                    "borda",
                    Kind::Generic
                }
            },
            {
                "bordaCor",
                {
                    "bordaCor",
                    Kind::Color
                }
            },
            {
                "corBorda",
                {
                    "bordaCor",
                    Kind::Color
                }
            },
            {
                "borderColor",
                {
                    "bordaCor",
                    Kind::Color
                }
            },
            {
                "bordaLargura",
                {
                    "bordaLargura",
                    Kind::Dimension
                }
            },
            {
                "larguraBorda",
                {
                    "bordaLargura",
                    Kind::Dimension
                }
            },
            {
                "borderWidth",
                {
                    "bordaLargura",
                    Kind::Dimension
                }
            },
            {
                "bordaEstilo",
                {
                    "bordaEstilo",
                    Kind::Text
                }
            },
            {
                "borderStyle",
                {
                    "bordaEstilo",
                    Kind::Text
                }
            },
            {
                "raio",
                {
                    "raio",
                    Kind::Dimension
                }
            },
            {
                "raioBorda",
                {
                    "raio",
                    Kind::Dimension
                }
            },
            {
                "borderRadius",
                {
                    "raio",
                    Kind::Dimension
                }
            },
            {
                "fonte",
                {
                    "fonte",
                    Kind::Text
                }
            },
            {
                "fontFamily",
                {
                    "fonte",
                    Kind::Text
                }
            },
            {
                "estiloFonte",
                {
                    "estiloFonte",
                    Kind::Text
                }
            },
            {
                "fontStyle",
                {
                    "estiloFonte",
                    Kind::Text
                }
            },
            {
                "tamanhoFonte",
                {
                    "tamanhoFonte",
                    Kind::Dimension
                }
            },
            {
                "fontSize",
                {
                    "tamanhoFonte",
                    Kind::Dimension
                }
            },
            {
                "pesoFonte",
                {
                    "pesoFonte",
                    Kind::Generic
                }
            },
            {
                "fontWeight",
                {
                    "pesoFonte",
                    Kind::Generic
                }
            },
            {
                "alinhamento",
                {
                    "alinhamento",
                    Kind::Text
                }
            },
            {
                "textAlign",
                {
                    "alinhamento",
                    Kind::Text
                }
            },
            {
                "decoracao",
                {
                    "decoracao",
                    Kind::Text
                }
            },
            {
                "textDecoration",
                {
                    "decoracao",
                    Kind::Text
                }
            },
            {
                "alturaLinha",
                {
                    "alturaLinha",
                    Kind::Dimension
                }
            },
            {
                "lineHeight",
                {
                    "alturaLinha",
                    Kind::Dimension
                }
            },
            {
                "espacamentoLetras",
                {
                    "espacamentoLetras",
                    Kind::Dimension
                }
            },
            {
                "letterSpacing",
                {
                    "espacamentoLetras",
                    Kind::Dimension
                }
            },
            {
                "layout",
                {
                    "layout",
                    Kind::Layout
                }
            },
            {
                "display",
                {
                    "layout",
                    Kind::Layout
                }
            },
            {
                "flex",
                {
                    "flex",
                    Kind::Generic
                }
            },
            {
                "direcao",
                {
                    "direcao",
                    Kind::Text
                }
            },
            {
                "direction",
                {
                    "direcao",
                    Kind::Text
                }
            },
            {
                "flexDirection",
                {
                    "direcao",
                    Kind::Text
                }
            },
            {
                "alinhar",
                {
                    "alinhar",
                    Kind::Text
                }
            },
            {
                "alignItems",
                {
                    "alinhar",
                    Kind::Text
                }
            },
            {
                "justificar",
                {
                    "justificar",
                    Kind::Text
                }
            },
            {
                "justifyContent",
                {
                    "justificar",
                    Kind::Text
                }
            },
            {
                "gap",
                {
                    "gap",
                    Kind::Dimension
                }
            },
            {
                "colunas",
                {
                    "colunas",
                    Kind::Generic
                }
            },
            {
                "gridColumns",
                {
                    "colunas",
                    Kind::Generic
                }
            },
            {
                "linhas",
                {
                    "linhas",
                    Kind::Generic
                }
            },
            {
                "gridRows",
                {
                    "linhas",
                    Kind::Generic
                }
            },
            {
                "posicao",
                {
                    "posicao",
                    Kind::Position
                }
            },
            {
                "position",
                {
                    "posicao",
                    Kind::Position
                }
            },
            {
                "topo",
                {
                    "topo",
                    Kind::Dimension
                }
            },
            {
                "top",
                {
                    "topo",
                    Kind::Dimension
                }
            },
            {
                "direita",
                {
                    "direita",
                    Kind::Dimension
                }
            },
            {
                "right",
                {
                    "direita",
                    Kind::Dimension
                }
            },
            {
                "baixo",
                {
                    "baixo",
                    Kind::Dimension
                }
            },
            {
                "bottom",
                {
                    "baixo",
                    Kind::Dimension
                }
            },
            {
                "esquerda",
                {
                    "esquerda",
                    Kind::Dimension
                }
            },
            {
                "left",
                {
                    "esquerda",
                    Kind::Dimension
                }
            },
            {
                "zIndex",
                {
                    "zIndex",
                    Kind::Generic
                }
            },
            {
                "hover",
                {
                    "hover",
                    Kind::State
                }
            },
            {
                "foco",
                {
                    "foco",
                    Kind::State
                }
            },
            {
                "focus",
                {
                    "foco",
                    Kind::State
                }
            },
            {
                "ativo",
                {
                    "ativo",
                    Kind::State
                }
            },
            {
                "active",
                {
                    "ativo",
                    Kind::State
                }
            },
            {
                "desabilitado",
                {
                    "desabilitado",
                    Kind::State
                }
            },
            {
                "disabled",
                {
                    "desabilitado",
                    Kind::State
                }
            },
            {
                "transicao",
                {
                    "transicao",
                    Kind::Transition
                }
            },
            {
                "transition",
                {
                    "transicao",
                    Kind::Transition
                }
            },
            {
                "escala",
                {
                    "escala",
                    Kind::Transform
                }
            },
            {
                "scale",
                {
                    "escala",
                    Kind::Transform
                }
            },
            {
                "rotacao",
                {
                    "rotacao",
                    Kind::Transform
                }
            },
            {
                "rotation",
                {
                    "rotacao",
                    Kind::Transform
                }
            },
            {
                "moverX",
                {
                    "moverX",
                    Kind::Transform
                }
            },
            {
                "translateX",
                {
                    "moverX",
                    Kind::Transform
                }
            },
            {
                "moverY",
                {
                    "moverY",
                    Kind::Transform
                }
            },
            {
                "translateY",
                {
                    "moverY",
                    Kind::Transform
                }
            },
            {
                "sombra",
                {
                    "sombra",
                    Kind::Shadow
                }
            },
            {
                "boxShadow",
                {
                    "sombra",
                    Kind::Shadow
                }
            },
            {
                "sombraTexto",
                {
                    "sombraTexto",
                    Kind::Shadow
                }
            },
            {
                "textShadow",
                {
                    "sombraTexto",
                    Kind::Shadow
                }
            },
            {
                "responsivo",
                {
                    "responsivo",
                    Kind::Responsive
                }
            },
            {
                "responsive",
                {
                    "responsivo",
                    Kind::Responsive
                }
            },
            {
                "tema",
                {
                    "tema",
                    Kind::Generic
                }
            },
            {
                "theme",
                {
                    "tema",
                    Kind::Generic
                }
            },
            {
                "backgroundColor",
                {
                    "fundo",
                    Kind::Color
                }
            },
            {
                "corFundo",
                {
                    "fundo",
                    Kind::Color
                }
            },
            {
                "rotate",
                {
                    "rotacao",
                    Kind::Transform
                }
            },
            {
                "checked",
                {
                    "marcado",
                    Kind::State
                }
            },
            {
                "marcado",
                {
                    "marcado",
                    Kind::State
                }
            },
            {
                "selected",
                {
                    "selecionado",
                    Kind::State
                }
            },
            {
                "selecionado",
                {
                    "selecionado",
                    Kind::State
                }
            },
            {
                "cursor",
                {
                    "cursor",
                    Kind::Text
                }
            },
            {
                "boxSizing",
                {
                    "boxSizing",
                    Kind::Text
                }
            },
            {
                "modeloCaixa",
                {
                    "boxSizing",
                    Kind::Text
                }
            },
            {
                "visibility",
                {
                    "visibilidade",
                    Kind::Text
                }
            },
            {
                "visibilidade",
                {
                    "visibilidade",
                    Kind::Text
                }
            },
            {
                "gridTemplateColumns",
                {
                    "colunas",
                    Kind::Generic
                }
            },
            {
                "gridTemplateRows",
                {
                    "linhas",
                    Kind::Generic
                }
            },
            {
                "readOnly",
                {
                    "readOnly",
                    Kind::State
                }
            },
            {
                "readonly",
                {
                    "readOnly",
                    Kind::State
                }
            },
            {
                "somenteLeitura",
                {
                    "readOnly",
                    Kind::State
                }
            },
            {
                "invalid",
                {
                    "invalid",
                    Kind::State
                }
            },
            {
                "invalido",
                {
                    "invalid",
                    Kind::State
                }
            },
            {
                "ariaInvalid",
                {
                    "invalid",
                    Kind::State
                }
            }
        };
        return values;
    }

    const std::unordered_map < std::string,
    StyleSchema::Property > & additionalProperties() {
        using Property = StyleSchema::Property;
        static const auto additional = [] {
            std::unordered_map < std::string,
            Property > out;
            const auto add = [&](const char * english, const char * portuguese, Kind kind) {
                const std::string canonical = * portuguese?portuguese: english;
                out.emplace(english, Property {
                    canonical,
                    kind,
                    false
                    });
                if (* portuguese)
                out.emplace(portuguese, Property {
                    canonical,
                    kind,
                    false
                    });
            };
            add("aspectRatio", "aspecto", Kind::Generic);
            add("backgroundImage", "imagemFundo", Kind::Text);
            add("backgroundSize", "tamanhoFundo", Kind::Text);
            add("backgroundPosition", "posicaoFundo", Kind::Text);
            add("backgroundRepeat", "repetirFundo", Kind::Text);
            add("borderTop", "bordaTopo", Kind::Generic);
            add("borderRight", "bordaDireita", Kind::Generic);
            add("borderBottom", "bordaBaixo", Kind::Generic);
            add("borderLeft", "bordaEsquerda", Kind::Generic);
            add("borderTopLeftRadius", "raioTopoEsquerdo", Kind::Dimension);
            add("borderTopRightRadius", "raioTopoDireito", Kind::Dimension);
            add("borderBottomLeftRadius", "raioBaixoEsquerdo", Kind::Dimension);
            add("borderBottomRightRadius", "raioBaixoDireito", Kind::Dimension);
            add("wordSpacing", "espacamentoPalavras", Kind::Dimension);
            add("textTransform", "transformarTexto", Kind::Text);
            add("whiteSpace", "espacoBranco", Kind::Text);
            add("wordBreak", "quebraPalavra", Kind::Text);
            add("flexGrow", "crescer", Kind::Generic);
            add("flexShrink", "encolher", Kind::Generic);
            add("flexBasis", "baseFlex", Kind::Dimension);
            add("flexWrap", "quebrarFlex", Kind::Text);
            add("alignContent", "alinharConteudo", Kind::Text);
            add("alignSelf", "alinharSelf", Kind::Text);
            add("order", "ordem", Kind::Generic);
            add("rowGap", "gapLinha", Kind::Dimension);
            add("columnGap", "gapColuna", Kind::Dimension);
            add("grid", "", Kind::Generic);
            add("gridTemplateAreas", "areas", Kind::Text);
            for (const char * property: {
                "gridColumn",
                "gridRow",
                "gridArea",
                "autoColumns",
                "autoRows",
                "autoFlow",
                "justifyItems",
                "justifySelf",
                "placeItems",
                "placeContent",
                "placeSelf",
                "overflow",
                "overflowX",
                "overflowY",
                "transform",
                "transformOrigin",
                "pointerEvents",
                "userSelect",
                "resize",
                "filter",
                "backdropFilter",
                "transitionProperty",
                "transitionTimingFunction",
                "animationName",
                "animationDirection",
                "animationFillMode",
                "animationPlayState",
                "animationTimingFunction",
                "scrollBehavior",
                "scrollSnapType",
                "scrollSnapAlign",
                "listStyle",
                "listStyleType",
                "listStylePosition",
                "listStyleImage",
                "borderCollapse",
                "tableLayout",
                "captionSide"
                })
            add(property, "", Kind::Text);
            add("inset", "", Kind::Spacing);
            add("translate", "mover", Kind::Generic);
            add("blur", "", Kind::Dimension);
            add("brightness", "brilho", Kind::Generic);
            add("contrast", "contraste", Kind::Generic);
            add("saturate", "saturacao", Kind::Generic);
            add("caretColor", "", Kind::Color);
            add("accentColor", "", Kind::Color);
            for (const char * property: {
                "transitionDuration",
                "transitionDelay",
                "animationDuration",
                "animationDelay",
                "animationIterationCount",
                "animation"
                })
            add(property, "", Kind::Generic);
            add("keyframes", "quadrosChave", Kind::Generic);
            out.insert_or_assign("animacao", out.at("animation"));
            out.insert_or_assign("origemTransformacao", out.at("transformOrigin"));
            out.insert_or_assign("filtro", out.at("filter"));
            for (const char * property: {
                "scrollMargin",
                "scrollPadding",
                "borderSpacing"
                })
            add(property, "", Kind::Spacing);
            for (const char * property: {
                "focusVisible",
                "focusWithin",
                "required",
                "valid",
                "firstChild",
                "lastChild",
                "nthChild",
                "empty"
                })
            add(property, "", Kind::State);
            for (const auto & entry: std::vector < std::pair < std::string, std::string >> {
                {
                    "transbordamento",
                    "overflow"
                    },
                    {
                        "transbordamentoX",
                        "overflowX"
                    },
                    {
                        "transbordamentoY",
                        "overflowY"
                    },
                    {
                        "quebraFlex",
                        "flexWrap"
                    },
                    {
                        "gridAutoColumns",
                        "autoColumns"
                    },
                    {
                        "gridAutoRows",
                        "autoRows"
                    },
                    {
                        "gridAutoFlow",
                        "autoFlow"
                    },
                    {
                        "eventosPonteiro",
                        "pointerEvents"
                    },
                    {
                        "selecaoUsuario",
                        "userSelect"
                    },
                    {
                        "redimensionar",
                        "resize"
                    },
                    {
                        "quadrosChave",
                        "keyframes"
                    }
                })
            if (out.count(entry.second)) out.insert_or_assign(entry.first, out.at(entry.second));
            // Modern CSS properties: browser validates values; no raw rule injection.
            for (const char *property : {
                "alignTracks",
                "animationComposition",
                "animationRange",
                "animationRangeStart",
                "animationRangeEnd",
                "animationTimeline",
                "appearance",
                "aspectRatio",
                "backdropFilter",
                "backfaceVisibility",
                "backgroundAttachment",
                "backgroundBlendMode",
                "backgroundClip",
                "backgroundColor",
                "backgroundOrigin",
                "backgroundPositionX",
                "backgroundPositionY",
                "blockSize",
                "borderBlock",
                "borderBlockColor",
                "borderBlockEnd",
                "borderBlockEndColor",
                "borderBlockEndStyle",
                "borderBlockEndWidth",
                "borderBlockStart",
                "borderBlockStartColor",
                "borderBlockStartStyle",
                "borderBlockStartWidth",
                "borderBlockStyle",
                "borderBlockWidth",
                "borderBottomColor",
                "borderBottomStyle",
                "borderBottomWidth",
                "borderEndEndRadius",
                "borderEndStartRadius",
                "borderImage",
                "borderImageOutset",
                "borderImageRepeat",
                "borderImageSlice",
                "borderImageSource",
                "borderImageWidth",
                "borderInline",
                "borderInlineColor",
                "borderInlineEnd",
                "borderInlineEndColor",
                "borderInlineEndStyle",
                "borderInlineEndWidth",
                "borderInlineStart",
                "borderInlineStartColor",
                "borderInlineStartStyle",
                "borderInlineStartWidth",
                "borderInlineStyle",
                "borderInlineWidth",
                "borderLeftColor",
                "borderLeftStyle",
                "borderLeftWidth",
                "borderRightColor",
                "borderRightStyle",
                "borderRightWidth",
                "borderStartEndRadius",
                "borderStartStartRadius",
                "borderTopColor",
                "borderTopStyle",
                "borderTopWidth",
                "boxDecorationBreak",
                "breakAfter",
                "breakBefore",
                "breakInside",
                "clipPath",
                "colorScheme",
                "columnCount",
                "columnFill",
                "columnRule",
                "columnRuleColor",
                "columnRuleStyle",
                "columnRuleWidth",
                "columnSpan",
                "columnWidth",
                "columns",
                "contain",
                "containIntrinsicBlockSize",
                "containIntrinsicHeight",
                "containIntrinsicInlineSize",
                "containIntrinsicSize",
                "containIntrinsicWidth",
                "container",
                "containerName",
                "containerType",
                "content",
                "contentVisibility",
                "counterIncrement",
                "counterReset",
                "counterSet",
                "direction",
                "emptyCells",
                "fieldSizing",
                "font",
                "fontFeatureSettings",
                "fontKerning",
                "fontLanguageOverride",
                "fontOpticalSizing",
                "fontPalette",
                "fontSizeAdjust",
                "fontStretch",
                "fontSynthesis",
                "fontSynthesisSmallCaps",
                "fontSynthesisStyle",
                "fontSynthesisWeight",
                "fontVariant",
                "fontVariantAlternates",
                "fontVariantCaps",
                "fontVariantEastAsian",
                "fontVariantLigatures",
                "fontVariantNumeric",
                "fontVariantPosition",
                "fontVariationSettings",
                "forcedColorAdjust",
                "gridAutoColumns",
                "gridAutoFlow",
                "gridAutoRows",
                "gridColumnEnd",
                "gridColumnStart",
                "gridRowEnd",
                "gridRowStart",
                "gridTemplate",
                "hangingPunctuation",
                "hyphenateCharacter",
                "hyphens",
                "imageOrientation",
                "imageRendering",
                "initialLetter",
                "inlineSize",
                "insetBlock",
                "insetBlockEnd",
                "insetBlockStart",
                "insetInline",
                "insetInlineEnd",
                "insetInlineStart",
                "isolation",
                "lineBreak",
                "lineClamp",
                "listStyleImage",
                "marginBlock",
                "marginBlockEnd",
                "marginBlockStart",
                "marginInline",
                "marginInlineEnd",
                "marginInlineStart",
                "marginTrim",
                "mask",
                "maskClip",
                "maskComposite",
                "maskImage",
                "maskMode",
                "maskOrigin",
                "maskPosition",
                "maskRepeat",
                "maskSize",
                "maskType",
                "maxBlockSize",
                "maxInlineSize",
                "minBlockSize",
                "minInlineSize",
                "mixBlendMode",
                "objectFit",
                "objectPosition",
                "offset",
                "offsetAnchor",
                "offsetDistance",
                "offsetPath",
                "offsetPosition",
                "offsetRotate",
                "outline",
                "outlineColor",
                "outlineOffset",
                "outlineStyle",
                "outlineWidth",
                "overflowAnchor",
                "overflowClipMargin",
                "overflowWrap",
                "overscrollBehavior",
                "overscrollBehaviorBlock",
                "overscrollBehaviorInline",
                "overscrollBehaviorX",
                "overscrollBehaviorY",
                "paddingBlock",
                "paddingBlockEnd",
                "paddingBlockStart",
                "paddingInline",
                "paddingInlineEnd",
                "paddingInlineStart",
                "paintOrder",
                "perspective",
                "perspectiveOrigin",
                "printColorAdjust",
                "quotes",
                "rotate",
                "rubyAlign",
                "rubyPosition",
                "scale",
                "scrollMarginBlock",
                "scrollMarginBlockEnd",
                "scrollMarginBlockStart",
                "scrollMarginBottom",
                "scrollMarginInline",
                "scrollMarginInlineEnd",
                "scrollMarginInlineStart",
                "scrollMarginLeft",
                "scrollMarginRight",
                "scrollMarginTop",
                "scrollPaddingBlock",
                "scrollPaddingBlockEnd",
                "scrollPaddingBlockStart",
                "scrollPaddingBottom",
                "scrollPaddingInline",
                "scrollPaddingInlineEnd",
                "scrollPaddingInlineStart",
                "scrollPaddingLeft",
                "scrollPaddingRight",
                "scrollPaddingTop",
                "scrollSnapStop",
                "scrollTimeline",
                "scrollTimelineAxis",
                "scrollTimelineName",
                "scrollbarColor",
                "scrollbarGutter",
                "scrollbarWidth",
                "shapeImageThreshold",
                "shapeMargin",
                "shapeOutside",
                "stroke",
                "strokeDasharray",
                "strokeDashoffset",
                "strokeLinecap",
                "strokeLinejoin",
                "strokeMiterlimit",
                "strokeOpacity",
                "strokeWidth",
                "fill",
                "fillOpacity",
                "fillRule",
                "tabSize",
                "textAlignLast",
                "textCombineUpright",
                "textDecorationColor",
                "textDecorationLine",
                "textDecorationSkipInk",
                "textDecorationStyle",
                "textDecorationThickness",
                "textEmphasis",
                "textEmphasisColor",
                "textEmphasisPosition",
                "textEmphasisStyle",
                "textIndent",
                "textJustify",
                "textOrientation",
                "textOverflow",
                "textRendering",
                "textShadow",
                "textSizeAdjust",
                "textUnderlineOffset",
                "textUnderlinePosition",
                "textWrap",
                "textWrapMode",
                "textWrapStyle",
                "touchAction",
                "transformBox",
                "transformStyle",
                "transitionBehavior",
                "unicodeBidi",
                "verticalAlign",
                "viewTimeline",
                "viewTimelineAxis",
                "viewTimelineInset",
                "viewTimelineName",
                "viewTransitionName",
                "whiteSpaceCollapse",
                "widows",
                "orphans",
                "willChange",
                "writingMode",
                "zoom",
            }) add(property, "", Kind::Generic);
            return out;
        }
        ();
        return additional;
    }

    void enrich(StyleSchema::Property & property, const std::string & name) {
        property.name = name;
        property.aliases.clear();
        for (const auto & entry: properties())
        if (entry.second.first == property.canonical)
        property.aliases.push_back(entry.first);
        for (const auto & entry: additionalProperties())
        if (entry.second.canonical == property.canonical) property.aliases.push_back(entry.first);
        std::sort(property.aliases.begin(), property.aliases.end());
        property.aliases.erase(std::unique(property.aliases.begin(), property.aliases.end()),
            property.aliases.end());
        property.contexts = {
            "ui"
        };
        property.renderers = {
            "UIStyleRenderer",
            "WebView2Renderer"
        };
        switch (property.kind) {
            case Kind::Color:
            property.valueType = "Color | String";
            if (property.canonical == "cor" || property.canonical == "fundo") {
                property.contexts = {
                    "terminal",
                    "jlshell",
                    "ui"
                };
                property.renderers = {
                    "TerminalStyleRenderer",
                    "JLShellStyleRenderer",
                    "UIStyleRenderer",
                    "WebView2Renderer"
                };
            }
            property.description = property.canonical == "cor"?"Define a cor de primeiro plano.": "Define uma cor de apresentação.";
            break;
            case Kind::Boolean:
            property.valueType = "Boolean";
            if (property.canonical == "negrito" || property.canonical == "italico" || property.canonical == "sublinhado") {
                property.contexts = {
                    "terminal",
                    "jlshell",
                    "ui"
                };
                property.renderers = {
                    "TerminalStyleRenderer",
                    "JLShellStyleRenderer",
                    "UIStyleRenderer",
                    "WebView2Renderer"
                };
            }
            property.description = "Ativa ou desativa uma característica visual.";
            break;
            case Kind::Dimension:
            case Kind::Spacing:
            property.valueType = "Number | StyleLength | String";
            property.description = "Define uma dimensão ou espaçamento visual.";
            break;
            case Kind::Opacity:
            property.valueType = "Number (0..1)";
            property.description = "Define a opacidade entre zero e um.";
            break;
            case Kind::State:
            property.valueType = "Object";
            property.description = "Define um estado ou condição visual da interface.";
            break;
            default:
            property.valueType = property.kind == Kind::Text?"String": "Object | String | Number";
            property.description = "Define uma propriedade de apresentação.";
            break;
        }
    }

    std::size_t distance(const std::string & a, const std::string & b) {
        std::vector < std::size_t > before(b.size() + 1),
        current(b.size() + 1);
        for (std::size_t j = 0; j <= b.size(); ++j)
        before[j] = j;
        for (std::size_t i = 1; i <= a.size(); ++i) {
            current[0] = i;
            for (std::size_t j = 1; j <= b.size(); ++j)
            current[j] = std::min({
                current[j - 1] + 1,
                before[j] + 1,
                before[j - 1] +(a[i - 1] == b[j - 1]?0U: 1U)
                });
            before.swap(current);
        }
        return before[b.size()];
    }

    bool dimension(const Value & value) {
        if (value.tipo == ValueType::NUMBER)
        return std::isfinite(value.numero);
        if (value.tipo == ValueType::STYLE_LENGTH)
        return std::isfinite(value.comprimento.value) &&!styleAngle(value.comprimento.unit);
        if (value.tipo != ValueType::STRING)
        return false;
        static const std::regex pattern(R"(^-?(?:[0-9]+(?:\.[0-9]+)?|\.[0-9]+)(?:px|%|vw|vh|rem|em|pt|vmin|vmax|svw|svh|lvw|lvh|dvw|dvh|ch|ex)?$)");
        return value.texto == "auto" || value.texto == "min-content" || value.texto == "max-content" ||
        std::regex_match(value.texto, pattern);
    }

    bool nonnegative(const Value & value) {
        return dimension(value) &&
        (value.tipo != ValueType::NUMBER || value.numero >= 0) &&
        (value.tipo != ValueType::STYLE_LENGTH || value.comprimento.value >= 0) &&
        (value.tipo != ValueType::STRING || value.texto.empty() || value.texto.front() != '-');
    }

    bool requiresNonnegative(const std::string & name) {
        return name == "largura" || name == "altura" || name == "minLargura" ||
        name == "maxLargura" || name == "minAltura" || name == "maxAltura" ||
        name == "paddingTopo" || name == "paddingDireita" ||
        name == "paddingBaixo" || name == "paddingEsquerda" ||
        name == "bordaLargura" || name == "raio" ||
        name == "tamanhoFonte" || name == "alturaLinha" || name == "gap";
    }

    void invalid(const std::string & property, const std::string & expected, const Value & value) {
        throw std::runtime_error("StyleValueError: valor inválido para '" + property + "'. Recebido: " +
            value.toString() + ". Esperado: " + expected + ".");
    }

    void invalidColor(const std::string & property, const std::string & expected,
        const Value & value) {
        throw std::runtime_error("StyleColorError: cor inválida para '" + property + "'. Recebido: " +
            value.toString() + ". Esperado: " + expected + ".");
    }
}

StyleSchema::Property StyleSchema::resolve(const std::string & name) {
    if (name.find('-') != std::string::npos) {
        std::string camel;
        bool upper = false;
        for (const unsigned char c: name)
        if (c == '-') upper = true;
        else {
            camel += static_cast < char >(upper?std::toupper(c): c);
            upper = false;
        }
        auto result = resolve(camel);
        result.name = name;
        return result;
    }
    const auto found = properties().find(name);
    if (found != properties().end()) {
        const auto & canonical = found->second.first;
        static const std::unordered_map < std::string,
        bool > modelOnly = {
            {
                "borda",
                true
            },
            {
                "bordaEstilo",
                true
            },
            {
                "espacamentoLetras",
                true
            },
            {
                "flex",
                true
            },
            {
                "justificar",
                true
            },
            {
                "linhas",
                true
            },
            {
                "transicao",
                true
            },
            {
                "rotacao",
                true
            },
            {
                "sombra",
                true
            },
            {
                "sombraTexto",
                true
            },
            {
                "responsivo",
                true
            },
            {
                "tema",
                true
            }
        };
        Property result {
            canonical,
            found->second.second,
            !modelOnly.count(canonical)
        };
        enrich(result, name);
        return result;
    }

    // Known CSS-inspired model properties. The Win32 capability gate rejects
    // these at open(), rather than accepting a property and silently ignoring it.
    const auto & additional = additionalProperties();
    const auto known = additional.find(name);
    if (known != additional.end()) {
        auto result = known->second;
        enrich(result, name);
        return result;
    }

    std::string suggestion;
    std::size_t best = std::numeric_limits < std::size_t >::max();
    for (const auto & item: properties()) {
        const std::size_t score = distance(name, item.first);
        if (score < best) {
            best = score;
            suggestion = item.first;
        }
    }
    std::string message = "StylePropertyError: propriedade de estilo desconhecida '" + name + "'.";
    if (best <= 3)
    message += " Você quis dizer '" + suggestion + "'?";
    throw std::runtime_error(message);
}

bool StyleSchema::supportsContext(const Property & property, const std::string & context) {
    return std::find(property.contexts.begin(), property.contexts.end(),
        context) != property.contexts.end();
}

std::vector < StyleSchema::Property > StyleSchema::propertiesForContext(const std::string & context) {
    std::vector < Property > result;
    result.reserve(properties().size());
    for (const auto & entry: properties()) {
        auto property = resolve(entry.first);
        if (supportsContext(property, context))
        result.push_back(std::move(property));
    }
    for (const auto & entry: additionalProperties()) {
        auto property = resolve(entry.first);
        if (supportsContext(property, context)) result.push_back(std::move(property));
    }
    std::sort(result.begin(), result.end(), [](const Property & left, const Property & right) {
        return left.name < right.name;
        });
    return result;
}

void StyleSchema::validate(const Property & property, const Value & value) {
    switch (property.kind) {
        case Kind::Dimension:
        if (!dimension(value))
        invalid(property.canonical,
            "número (px implícito), auto ou dimensão com px, %, vw, vh, rem, em ou pt", value);
        if (requiresNonnegative(property.canonical) &&!nonnegative(value))
        invalid(property.canonical, "dimensão não negativa", value);
        break;
        case Kind::Color:
        if (value.tipo == ValueType::COLOR)
        break;
        if (value.tipo != ValueType::STRING || value.texto.empty())
        invalidColor(property.canonical, "nome de cor, hexadecimal ou função rgb()/hsl() não vazia",
            value);
        if (value.texto.front() == '#') {
            static const std::regex hex(R"(^#(?:[0-9a-fA-F]{3}|[0-9a-fA-F]{4}|[0-9a-fA-F]{6}|[0-9a-fA-F]{8})$)");
            if (!std::regex_match(value.texto, hex))
            invalidColor(property.canonical, "hexadecimal #RGB, #RGBA, #RRGGBB ou #RRGGBBAA",
                value);
        }
        break;
        case Kind::Boolean:
        if (value.tipo != ValueType::BOOLEAN)
        invalid(property.canonical, "booleano (true/false)", value);
        break;
        case Kind::Text:
        if (value.tipo != ValueType::STRING)
        invalid(property.canonical, "texto", value);
        if (property.canonical == "boxSizing" && value.texto != "border-box" && value.texto != "content-box" &&
            value.texto != "caixa-borda" && value.texto != "caixa-conteudo")
        invalid(property.canonical, "border-box/caixa-borda ou content-box/caixa-conteudo", value);
        if (property.canonical == "cursor" && value.texto != "pointer" && value.texto != "ponteiro" &&
            value.texto != "default" && value.texto != "auto" && value.texto != "text")
        invalid(property.canonical, "pointer, ponteiro, default, auto ou text", value);
        if (property.canonical == "visibilidade" && value.texto != "visible" && value.texto != "visivel" &&
            value.texto != "hidden" && value.texto != "oculto")
        invalid(property.canonical, "visible/visivel ou hidden/oculto", value);
        break;
        case Kind::Layout:
        if (value.tipo != ValueType::STRING ||
            (value.texto != "flex" && value.texto != "grid" && value.texto != "bloco" &&
                value.texto != "block" && value.texto != "inline" && value.texto != "inline-block" &&
                value.texto != "inlineBlock" && value.texto != "inline-flex" && value.texto != "inlineFlex" &&
                value.texto != "nenhum" && value.texto != "none"))
        invalid(property.canonical,
            "block, inline, inline-block, flex, grid, none ou aliases em português", value);
        break;
        case Kind::Position:
        if (value.tipo != ValueType::STRING ||
            (value.texto != "estatica" && value.texto != "static" && value.texto != "relativa" &&
                value.texto != "relative" && value.texto != "absoluta" && value.texto != "absolute" &&
                value.texto != "fixa" && value.texto != "fixed" && value.texto != "sticky"))
        invalid(property.canonical, "posição estática, relativa, absoluta, fixa ou sticky", value);
        break;
        case Kind::Opacity:
        if (value.tipo != ValueType::NUMBER ||!std::isfinite(value.numero) || value.numero < 0 || value.numero > 1)
        invalid(property.canonical, "número entre 0 e 1", value);
        break;
        case Kind::Spacing:
        if (value.tipo == ValueType::LISTA && value.lista) {
            if (value.lista->valores.empty() || value.lista->valores.size() > 4)
            invalid(property.canonical, "uma dimensão ou lista de 1 a 4 dimensões", value);
            for (const Value & part: value.lista->valores)
            if (!dimension(part))
            invalid(property.canonical, "lista de dimensões válidas", value);
            if (property.canonical == "padding")
            for (const Value & part: value.lista->valores)
            if (!nonnegative(part))
            invalid(property.canonical, "padding não negativo", value);
        }
        else if (!dimension(value))
        invalid(property.canonical, "uma dimensão ou lista de 1 a 4 dimensões", value);
        else if (property.canonical == "padding" &&!nonnegative(value))
        invalid(property.canonical, "padding não negativo", value);
        break;
        case Kind::State:
        case Kind::Responsive:
        if (value.tipo != ValueType::OBJECT ||!value.objeto)
        invalid(property.canonical, "objeto estruturado", value);
        break;
        case Kind::Transition:
        case Kind::Shadow:
        if (value.tipo != ValueType::STRING &&(value.tipo != ValueType::OBJECT ||!value.objeto))
        invalid(property.canonical, "texto CSS ou objeto estruturado", value);
        if (value.tipo == ValueType::STRING && value.texto.empty())
        invalid(property.canonical, "texto CSS nao vazio", value);
        break;
        case Kind::Transform:
        if (property.canonical == "escala") {
            if (value.tipo != ValueType::NUMBER ||!std::isfinite(value.numero) || value.numero < 0)
            invalid(property.canonical, "número finito não negativo", value);
        }
        else if (property.canonical == "rotacao") {
            static const std::regex angle(R"(^-?(?:[0-9]+(?:\.[0-9]+)?|\.[0-9]+)(?:deg|rad|turn)$)");
            if (!(value.tipo == ValueType::NUMBER && std::isfinite(value.numero)) &&
                !(value.tipo == ValueType::STYLE_LENGTH && styleAngle(value.comprimento.unit) && std::isfinite(value.comprimento.value)) &&
                !(value.tipo == ValueType::STRING && std::regex_match(value.texto, angle)))
            invalid(property.canonical, "número de graus ou texto com deg/rad", value);
        }
        else if (!dimension(value))
        invalid(property.canonical, "dimensão válida", value);
        break;
        case Kind::Generic:
        if (property.canonical == "borda" || property.canonical == "bordaLargura") {
            if (property.canonical == "borda" && value.tipo == ValueType::STRING &&!value.texto.empty()) break;
            if (!nonnegative(value))
            invalid(property.canonical, "largura de borda não negativa", value);
        }
        else if (property.canonical == "zIndex") {
            if (value.tipo != ValueType::NUMBER ||!std::isfinite(value.numero) ||
                value.numero != std::floor(value.numero))
            invalid(property.canonical, "número inteiro", value);
        }
        else if (property.canonical == "pesoFonte") {
            if (value.tipo != ValueType::STRING &&
                !(value.tipo == ValueType::NUMBER && std::isfinite(value.numero) && value.numero > 0))
            invalid(property.canonical, "texto ou número positivo", value);
        }
        else if (property.canonical == "colunas" || property.canonical == "linhas") {
            if (value.tipo != ValueType::STRING && value.tipo != ValueType::LISTA &&
                !(value.tipo == ValueType::NUMBER && std::isfinite(value.numero) && value.numero > 0))
            invalid(property.canonical, "número positivo, lista ou texto de trilhas", value);
        }
        break;
    }
}

std::vector < std::string > StyleSchema::spacingSides(const std::string & canonical) {
    if (canonical == "margem")
    return {
        "margemTopo",
        "margemDireita",
        "margemBaixo",
        "margemEsquerda"
    };
    return {
        "paddingTopo",
        "paddingDireita",
        "paddingBaixo",
        "paddingEsquerda"
    };
}
