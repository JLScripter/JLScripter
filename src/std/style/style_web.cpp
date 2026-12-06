#include "std/style/style_web.hpp"
#include "std/ui/ui_schema.hpp"
#include "std/style/style_schema.hpp"
#include "std/style/style_metadata.hpp"
#include "std/style/style_module.hpp"
#include "runtime/core/object.hpp"
#include "runtime/core/list.hpp"
#include "diagnostics/runtime_error.hpp"
#include <algorithm>
#include <cctype>
#include <map>
#include <cmath>
#include <regex>
#include <set>

namespace {
    [[noreturn]] void fail(const std::string & text) {
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "UIWebStyleError: " + text, "ui.style");
    }
    std::string safe(std::string value) {
        if (value.size() > 8192) fail("valor CSS excede 8192 bytes.");
        std::string lower;
        for (unsigned char c: value) {
            if (c < 32 || c == 127 || c == '<' || c == '>' || c == '{' || c == '}' || c == ';' || c == '\\') fail("caractere CSS nao permitido.");
            lower += static_cast < char >(std::tolower(c));
        }
        for (const auto * token: {
            "url(",
            "expression(",
            "@import",
            "javascript:",
            "/*",
            "*/",
            "!important"
            })
        if (lower.find(token) != std::string::npos) fail("URLs, codigo ou escape de declaracao CSS nao sao permitidos.");
        // Whitespace between url and '(' is also rejected.
        lower.erase(std::remove_if(lower.begin(), lower.end(), [](unsigned char c) {
            return std::isspace(c);
            }), lower.end());
        if (lower.find("url(") != std::string::npos) fail("recursos CSS externos nao sao permitidos; use img com arquivo local.");
        if (lower.find("image-set(") != std::string::npos) fail("recursos CSS externos nao sao permitidos.");
        int balance=0; char quote=0;
        for(char c:value) {
            if(quote) { if(c==quote) quote=0; continue; }
            if(c=='\'' || c=='"') quote=c;
            else if(c=='(') ++balance;
            else if(c==')' && --balance<0) fail("parenteses CSS desbalanceados.");
        }
        if(quote || balance) fail("aspas ou parenteses CSS nao terminados.");
        return value;
    }
    std::string name(const std::string & canonical) {
        static const std::map < std::string,
        std::string > names = {
            {
                "largura",
                "width"
            },
            {
                "altura",
                "height"
            },
            {
                "minLargura",
                "min-width"
            },
            {
                "maxLargura",
                "max-width"
            },
            {
                "minAltura",
                "min-height"
            },
            {
                "maxAltura",
                "max-height"
            },
            {
                "cor",
                "color"
            },
            {
                "fundo",
                "background"
            },
            {
                "opacidade",
                "opacity"
            },
            {
                "margem",
                "margin"
            },
            {
                "margemTopo",
                "margin-top"
            },
            {
                "margemDireita",
                "margin-right"
            },
            {
                "margemBaixo",
                "margin-bottom"
            },
            {
                "margemEsquerda",
                "margin-left"
            },
            {
                "paddingTopo",
                "padding-top"
            },
            {
                "paddingDireita",
                "padding-right"
            },
            {
                "paddingBaixo",
                "padding-bottom"
            },
            {
                "paddingEsquerda",
                "padding-left"
            },
            {
                "borda",
                "border"
            },
            {
                "bordaCor",
                "border-color"
            },
            {
                "bordaLargura",
                "border-width"
            },
            {
                "bordaEstilo",
                "border-style"
            },
            {
                "raio",
                "border-radius"
            },
            {
                "fonte",
                "font-family"
            },
            {
                "tamanhoFonte",
                "font-size"
            },
            {
                "estiloFonte",
                "font-style"
            },
            {
                "pesoFonte",
                "font-weight"
            },
            {
                "alinhamento",
                "text-align"
            },
            {
                "decoracao",
                "text-decoration"
            },
            {
                "alturaLinha",
                "line-height"
            },
            {
                "espacamentoLetras",
                "letter-spacing"
            },
            {
                "layout",
                "display"
            },
            {
                "direcao",
                "flex-direction"
            },
            {
                "alinhar",
                "align-items"
            },
            {
                "justificar",
                "justify-content"
            },
            {
                "colunas",
                "grid-template-columns"
            },
            {
                "linhas",
                "grid-template-rows"
            },
            {
                "posicao",
                "position"
            },
            {
                "topo",
                "top"
            },
            {
                "direita",
                "right"
            },
            {
                "baixo",
                "bottom"
            },
            {
                "esquerda",
                "left"
            },
            {
                "transicao",
                "transition"
            },
            {
                "sombra",
                "box-shadow"
            },
            {
                "sombraTexto",
                "text-shadow"
            },
            {
                "visibilidade",
                "visibility"
            },
            {
                "aspecto",
                "aspect-ratio"
            },
            {
                "imagemFundo",
                "background-image"
            },
            {
                "tamanhoFundo",
                "background-size"
            },
            {
                "posicaoFundo",
                "background-position"
            },
            {
                "repetirFundo",
                "background-repeat"
            },
            {
                "bordaTopo",
                "border-top"
            },
            {
                "bordaDireita",
                "border-right"
            },
            {
                "bordaBaixo",
                "border-bottom"
            },
            {
                "bordaEsquerda",
                "border-left"
            },
            {
                "raioTopoEsquerdo",
                "border-top-left-radius"
            },
            {
                "raioTopoDireito",
                "border-top-right-radius"
            },
            {
                "raioBaixoEsquerdo",
                "border-bottom-left-radius"
            },
            {
                "raioBaixoDireito",
                "border-bottom-right-radius"
            },
            {
                "espacamentoPalavras",
                "word-spacing"
            },
            {
                "transformarTexto",
                "text-transform"
            },
            {
                "espacoBranco",
                "white-space"
            },
            {
                "quebraPalavra",
                "word-break"
            },
            {
                "crescer",
                "flex-grow"
            },
            {
                "encolher",
                "flex-shrink"
            },
            {
                "baseFlex",
                "flex-basis"
            },
            {
                "quebrarFlex",
                "flex-wrap"
            },
            {
                "alinharConteudo",
                "align-content"
            },
            {
                "alinharSelf",
                "align-self"
            },
            {
                "ordem",
                "order"
            },
            {
                "gapLinha",
                "row-gap"
            },
            {
                "gapColuna",
                "column-gap"
            },
            {
                "areas",
                "grid-template-areas"
            },
            {
                "autoColumns",
                "grid-auto-columns"
            },
            {
                "autoRows",
                "grid-auto-rows"
            },
            {
                "autoFlow",
                "grid-auto-flow"
            },
            {
                "mover",
                "translate"
            },
            {
                "brilho",
                "brightness"
            },
            {
                "contraste",
                "contrast"
            },
            {
                "saturacao",
                "saturate"
            }
        };
        if (auto it = names.find(canonical); it != names.end()) return it->second;
        std::string result;
        for (unsigned char c: canonical) {
            if (std::isupper(c)) {
                result += '-';
                result += static_cast < char >(std::tolower(c));
            } else result += static_cast < char >(c);
        }
        return result;
    }
    std::string atom(const Value & value, bool pixels = false) {
        if (value.tipo == ValueType::STYLE_LENGTH) return safe(value.toString());
        if (value.tipo == ValueType::NUMBER) { if(!std::isfinite(value.numero)) fail("numero CSS nao finito."); return value.toString() +(pixels?"px": ""); }
        if (value.tipo == ValueType::DURATION) return std::to_string(value.duracaoMs) + "ms";
        if (value.tipo == ValueType::COLOR) return safe(value.toString());
        if (value.tipo == ValueType::STRING) return safe(value.texto);
        if (value.tipo == ValueType::LISTA && value.lista) {
            std::string out;
            for (const auto & v: value.lista->valores) {
                if (!out.empty()) out += ' ';
                out += atom(v, pixels);
            }
            return out;
        }
        fail("tipo de valor sem representacao CSS.");
    }
    std::string translated(std::string value) {
        if(value=="bloco")return "block";
        if(value=="em-linha")return "inline";
        if(value=="bloco-em-linha")return "inline-block";
        static const std::map < std::string,
        std::string > map = {
            {
                "linha",
                "row"
            },
            {
                "coluna",
                "column"
            },
            {
                "centro",
                "center"
            },
            {
                "inicio",
                "start"
            },
            {
                "fim",
                "end"
            },
            {
                "esticar",
                "stretch"
            },
            {
                "relativa",
                "relative"
            },
            {
                "absoluta",
                "absolute"
            },
            {
                "estatica",
                "static"
            },
            {
                "fixa",
                "fixed"
            },
            {
                "nenhum",
                "none"
            },
            {
                "oculto",
                "hidden"
            },
            {
                "visivel",
                "visible"
            },
            {
                "ponteiro",
                "pointer"
            },
            {
                "caixa-borda",
                "border-box"
            },
            {
                "caixa-conteudo",
                "content-box"
            },
            {
                "esquerda",
                "left"
            },
            {
                "direita",
                "right"
            }
        };
        auto found = map.find(value);
        return found == map.end()?value: found->second;
    }
    std::string objectValue(const Object & object, const std::string & key,
        const std::string & fallback, bool pixels = false) {
        return object.existe(key)?atom(object.obter(key), pixels): fallback;
    }
    std::string selectorName(const StyleSheet::Rule & rule) {
        static const std::regex ident("^[A-Za-z_][A-Za-z0-9_-]*$");
        if (!std::regex_match(rule.name, ident)) fail("seletor invalido: " + rule.name);
        std::string s =(rule.selector == StyleSheet::Selector::Id?"#": rule.selector == StyleSheet::Selector::Class?".": "") + rule.name;
        if (rule.selector == StyleSheet::Selector::Element) {
            const auto tag = UIElements::webTagName(rule.name);
            s = rule.name == "root" ? "body" : tag == rule.name ? tag :
                tag + ":where([data-jls-tag=\"" + rule.name + "\"])";
        }
        if (!rule.pseudo.empty()) {
            if (rule.pseudo != "hover" && rule.pseudo != "focus" && rule.pseudo != "active" && rule.pseudo != "disabled") fail("pseudoestado nao suportado.");
            s += ':' + rule.pseudo;
        }
        return s;
    }
}
std::string StyleWeb::declarations(const StyleObject & style) {
    std::string css,
    transforms,
    filters;
    for (const auto & key: style.order()) {
        const auto & value = style.properties().at(key);
        const auto p = StyleSchema::resolve(key);
        if (p.kind == StyleSchema::Kind::State || p.kind == StyleSchema::Kind::Responsive || key == "keyframes" || key == "quadrosChave") continue;
        if (key == "tema") fail("tema deve ser aplicado antes da renderizacao.");
        if (key == "negrito" || key == "italico" || key == "sublinhado") {
            css +=(key == "negrito"?"font-weight:": key == "italico"?"font-style:": "text-decoration:") + std::string(value.booleano?(key == "negrito"?"bold": key == "italico"?"italic": "underline"): (key == "negrito"?"normal": key == "italico"?"normal": "none")) + ";";
            continue;
        }
        if (p.kind == StyleSchema::Kind::Transform) {
            transforms +=(key == "escala"?"scale(": key == "rotacao"?"rotate(": key == "moverX"?"translateX(": "translateY(") + atom(value,
                

                key == "moverX" || key == "moverY") +(key == "rotacao" && value.tipo == ValueType::NUMBER?"deg": "") + ") ";
            continue;
        }
        if (key == "blur" || key == "brilho" || key == "contraste" || key == "saturacao") {
            filters += name(key) + "(" + atom(value, key == "blur") + ") ";
            continue;
        }
        std::string rendered;
        ColorValue namedColor;
        if(p.kind==StyleSchema::Kind::Color && value.tipo==ValueType::STRING && ColorValue::named(value.texto,namedColor)) {
            css+=name(key)+":"+namedColor.toHex()+";";
            continue;
        }
        if (p.kind == StyleSchema::Kind::Transition && value.tipo == ValueType::OBJECT) {
            const auto & o = * value.objeto;
            const auto duration=[&](const char *pt,const char *en,const char *fallback) {
                const char *field=o.existe(pt)?pt:o.existe(en)?en:nullptr;
                if(!field)return std::string(fallback);
                const auto option=o.obter(field);
                return atom(option)+(option.tipo==ValueType::NUMBER?"ms":"");
            };
            auto prop=objectValue(o,"propriedade",objectValue(o,"property","all"));
            if(prop!="all")prop=name(StyleSchema::resolve(prop).canonical);
            rendered=prop+" "+duration("duracao","duration","200ms")+" "+objectValue(o,"easing","ease")+" "+duration("delay","delay","0ms");
        }
        else if (p.kind == StyleSchema::Kind::Shadow && value.tipo == ValueType::OBJECT) {
            const auto & o = * value.objeto;
            rendered = objectValue(o, "x", "0px", true) + " " + objectValue(o, "y", "0px",
                true) + " " + objectValue(o, "blur", "0px",
                true) + " " +(key == "sombra"?objectValue(o, "spread",
                "0px", true) + " ": "") + objectValue(o, "cor", "#000000");
        }
        else if ((key == "colunas" || key == "linhas") && value.tipo == ValueType::NUMBER) rendered = "repeat(" + value.toString() + ",minmax(0,1fr))";
        else if (key == "borda" && value.tipo == ValueType::NUMBER) rendered = atom(value,
            true) + " solid currentColor";
        else rendered = translated(atom(value,
            p.kind == StyleSchema::Kind::Dimension || p.kind == StyleSchema::Kind::Spacing));
        css += name(key) + ":" + safe(rendered) + ";";
    }
    if (!transforms.empty()) { auto at=css.find("transform:"); if(at!=std::string::npos){auto end=css.find(';',at); transforms=css.substr(at+10,end-at-10)+" "+transforms;css.erase(at,end-at+1);} css += "transform:" + transforms + ";"; }
    if (!filters.empty()) css += "filter:" + filters + ";";
    if (auto metadata = style.metadata()) for (const auto & effect: ([&] {
        auto effects=metadata->effects();
        if(const auto ui=metadata->forContext("ui"))effects.insert(effects.end(),ui->effects().begin(),ui->effects().end());
        return effects;
    }())) {
        const std::string animation = effect.name == "fade"?"jls-fade": effect.name == "piscar"?"jls-blink": effect.name == "digitar"?"jls-typing": "";
        if (animation.empty()) fail("efeito UI nao implementado: " + effect.name);
        auto option = [&](const char * k, const char * fallback) {
            auto i = effect.options.find(k);
            return i == effect.options.end()?std::string(fallback): atom(i->second);
        };
        const auto repeat = effect.options.find("repetir");
        std::string count = "1";
        if (repeat != effect.options.end()) count = repeat->second.tipo == ValueType::BOOLEAN?(repeat->second.booleano?"infinite": "1"): atom(repeat->second);
        css += "animation:" + animation + " " + option("duracao",
            "500ms") + " " +(effect.name == "digitar"?"steps(30,end)": "ease") + " " + option("delay",
                

            "0ms") + " " + count + " both;";
        if (effect.name == "digitar") css += "display:inline-block;overflow:hidden;white-space:nowrap;";
    }
    return css;
}
std::string StyleWeb::rules(const StyleObject & style, const std::string & selector) {
    if(selector.size()>1024 || selector.find_first_of("{};<>\\")!=std::string::npos) fail("seletor CSS inseguro.");
    std::string result = selector + "{" + declarations(style) + "}";
    for (const auto & key: style.order()) {
        const auto & value = style.properties().at(key);
        const auto p = StyleSchema::resolve(key);
        if (p.kind == StyleSchema::Kind::State) {
            auto nested = std::dynamic_pointer_cast < StyleObject >(value.nativo);
            if (!nested) continue;
            static const std::map < std::string,
            std::string > pseudos = {
                {
                    "foco",
                    "focus"
                },
                {
                    "ativo",
                    "active"
                },
                {
                    "desabilitado",
                    "disabled"
                },
                {
                    "marcado",
                    "checked"
                },
                {
                    "selecionado",
                    "checked"
                },
                {
                    "readOnly",
                    "read-only"
                }
            };
            const auto i = pseudos.find(key);
            const auto state = i == pseudos.end()?key: i->second;
            if (state == "hover" || state == "focus" || state == "active" || state == "disabled" || state == "checked" || state == "read-only" || state == "invalid") result += rules(* nested,
                

                selector + ":" + state);
            else fail("pseudoestado nao implementado: " + key);
        }
        if (p.kind == StyleSchema::Kind::Responsive && value.objeto) for (const auto & bp: value.objeto->ordem()) {
            const auto nested = std::dynamic_pointer_cast < StyleObject >(value.objeto->obter(bp).nativo);
            if (!nested) fail("breakpoint invalido.");
            std::string query;
            if (bp == "mobile" || bp == "celular") query = "(max-width:600px)";
            else if (bp == "tablet") query = "(min-width:601px) and (max-width:1024px)";
            else if (bp == "desktop") query = "(min-width:1025px)";
            else {
                if (!std::regex_match(bp,
                    std::regex("^[0-9]{1,5}px$"))) fail("breakpoint deve ser mobile/tablet/desktop ou Npx.");
                query = "(max-width:" + bp + ")";
            }
            result += "@media " + query + "{" + rules(* nested, selector) + "}";
        }
        if (key == "keyframes" || key == "quadrosChave") {
            if (value.tipo != ValueType::OBJECT ||!value.objeto || value.objeto->tamanho() > 64) fail("keyframes exige objeto com ate 64 animacoes.");
            for (const auto & animation: value.objeto->ordem()) {
                if (!std::regex_match(animation,
                    std::regex("^[A-Za-z][A-Za-z0-9_-]{0,63}$"))) fail("nome de animacao invalido.");
                const auto frames = value.objeto->obter(animation);
                if (frames.tipo != ValueType::OBJECT ||!frames.objeto || frames.objeto->tamanho() > 64) fail("quadros de animacao invalidos.");
                result += "@keyframes " + animation + "{";
                for (const auto & step: frames.objeto->ordem()) {
                    if (step != "from" && step != "to" &&!std::regex_match(step,
                        std::regex("^(?:100|[0-9]{1,2})(?:\\.[0-9]+)?%$"))) fail("posicao de keyframe invalida.");
                    if(step!="from" && step!="to" && std::stod(step.substr(0,step.size()-1))>100) fail("posicao de keyframe fora de 0 a 100%.");
                    auto frame = frames.objeto->obter(step);
                    if (frame.tipo != ValueType::OBJECT ||!frame.objeto) fail("frame deve ser objeto de estilo.");
                    result += step + "{" + declarations(* StyleModule::criarEstilo(frame.objeto)) + "}";
                }
                result += "}";
            }
        }
    }
    return result;
}
std::string StyleWeb::sheet(const StyleSheet & sheet) {
    std::string out;
    for (const auto & rule: sheet.entries()) out += rules(* rule.style, selectorName(rule));
    return out;
}
std::string StyleWeb::registry(const StyleRegistry::Snapshot & snapshot) {
    return sheet(StyleSheet(snapshot.rules));
}
std::string StyleWeb::base() {
    return R"CSS(
:root{color-scheme:light}body{background:white} [data-jls-tag="row"]{display:flex;flex-direction:row}[data-jls-tag="column"],[data-jls-tag="stack"]{display:flex;flex-direction:column}[data-jls-tag="card"]{display:block;border-radius:12px;padding:16px}img{max-width:100%;height:auto}[hidden]{display:none!important}
@keyframes jls-fade{from{opacity:0}to{opacity:1}}@keyframes jls-blink{50%{opacity:0}}@keyframes jls-typing{from{max-width:0}to{max-width:100%}}
@media(prefers-reduced-motion:reduce){*,*::before,
    *::after{animation:none!important;transition:none!important;scroll-behavior:auto!important}}
)CSS";
}
