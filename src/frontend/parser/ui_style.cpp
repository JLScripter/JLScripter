#include "frontend/parser/parser.hpp"
#include "std/ui/ui_schema.hpp"
#include "std/style/style_schema.hpp"
#include "runtime/core/color_value.hpp"
#include "runtime/core/value.hpp"

#include <stdexcept>
#include <unordered_set>

namespace
{
std::string styleTokenDescription(const Token &token)
{
    if (token.tipo == TokenType::FIM) return "fim do arquivo";
    if (!token.lexema.empty()) return "'" + token.lexema + "'";
    return nomeToken(token.tipo);
}

[[noreturn]] void throwStyleSelectorError(const Token &location,
                                          const std::string &selector,
                                          const Token &unexpected,
                                          const std::string &message,
                                          const std::string &cause,
                                          const std::string &hint)
{
    JLRuntimeError error(JLErrorCode::UI_STYLE, message, "style", "seletor",
                         "'{'", styleTokenDescription(unexpected), selector,
                         hint, cause);
    error.sourceLine = location.linhaInicio;
    error.sourceColumn = location.colunaInicio;
    error.sourceIsData = false;
    throw error;
}

}

namespace
{
bool styleContextProperty(const std::string &name)
{
    return name == "terminal" || name == "jlshell" || name == "ui" || name == "hover" ||
           name == "focus" || name == "foco" || name == "active" || name == "ativo";
}

bool styleEffectProperty(const std::string &name)
{
    return name == "efeito" || name == "effect" || name == "duracao" || name == "duration" ||
           name == "delay" || name == "repetir" || name == "repeat";
}

void validateStyleLiteral(const std::string &name, ASTNode *value)
{
    if (styleContextProperty(name) || styleEffectProperty(name)) return;
    const auto property = StyleSchema::resolve(name);
    Value literal;
    bool knownLiteral = true;
    switch (value->tipo)
    {
    case NodeType::NUMBER: literal = Value::fromNumber(static_cast<NumberNode *>(value)->valor); break;
    case NodeType::STRING: literal = Value::fromString(static_cast<StringNode *>(value)->valor); break;
    case NodeType::BOOLEAN: literal = Value::fromBoolean(static_cast<BooleanNode *>(value)->valor); break;
    case NodeType::COLOR:
    {
        ColorValue color;
        if (ColorValue::parseHex(static_cast<ColorNode *>(value)->valor, color)) literal = Value::fromColor(color);
        else { literal = Value::fromString(static_cast<ColorNode *>(value)->valor); }
        break;
    }
    default: knownLiteral = false; break;
    }
    if (knownLiteral) StyleSchema::validate(property, literal);
}

void validateStyleObjectContext(ASTNode *node, const std::string &context)
{
    if (!node || node->tipo != NodeType::OBJECT) return;
    for (const auto &entry : static_cast<ObjectNode *>(node)->propriedades)
    {
        if (context == "terminal" && (styleContextProperty(entry.first) || styleEffectProperty(entry.first)))
            throw std::runtime_error("StylePropertyContextError: propriedade/contexto '" + entry.first +
                                     "' não pode ser usado dentro de terminal.");
        const auto property = StyleSchema::resolve(entry.first);
        if (!StyleSchema::supportsContext(property, context))
            throw std::runtime_error("StylePropertyContextError: propriedade '" + entry.first +
                                     "' não é compatível com o contexto '" + context + "'.");
        validateStyleLiteral(entry.first, entry.second);
        if (property.kind == StyleSchema::Kind::State)
            validateStyleObjectContext(entry.second, "ui");
    }
}
}

UIElementNode *Parser::uiRoot()
{
    consumir(TokenType::CHAVE_ABRE, "Esperado '{' no inicio da interface.");
    std::vector<UIElementNode *> children;
    while (!verificar(TokenType::CHAVE_FECHA) && !terminou())
    {
        children.push_back(uiElement());
        aceitar(TokenType::VIRGULA);
        aceitar(TokenType::PONTO_VIRGULA);
    }
    consumir(TokenType::CHAVE_FECHA, "Esperado '}' no fim da interface.");
    if (children.empty())
        throw std::runtime_error("UIElementError: a interface precisa de elementos.");
    return criarNo<UIElementNode>("root", nullptr, std::vector<UIElementNode::Attribute>{}, std::move(children));
}

UIElementNode *Parser::uiElement()
{
    struct DepthGuard
    {
        size_t &depth;
        explicit DepthGuard(size_t &value) : depth(value)
        {
            if (++depth > 128)
            {
                --depth;
                throw std::runtime_error("UIElementError: interface excede 128 niveis.");
            }
        }
        ~DepthGuard() { --depth; }
    } guard(profundidade);
    // Reserved words (switch, time, var...) are element names only in this context.
    const Token token = avancar();
    const auto &definition = UIElements::require(token.lexema);
    const auto &type = definition.canonicalName;
    ASTNode *content = nullptr;
    std::vector<UIElementNode::Attribute> attributes;
    std::unordered_set<std::string> names;
    const auto add = [&](const std::string &name, ASTNode *value)
    {
        const auto canonical = UIElements::attributeName(name);
        if (!names.insert(canonical).second)
            throw std::runtime_error("UIAttributeError: atributo duplicado '" + canonical + "'.");
        UIElements::attribute(type, canonical);
        attributes.push_back({canonical, value});
    };
    if (aceitar(TokenType::PARENTESE_ABRE))
    {
        while (!verificar(TokenType::PARENTESE_FECHA) && !terminou())
        {
            if (proximo(TokenType::ATRIBUICAO))
            {
                const auto name = avancar().lexema;
                avancar();
                add(name, expressao());
            }
            else if (UIElements::booleanAttribute(atual().lexema) &&
                     (proximo(TokenType::VIRGULA) || proximo(TokenType::PARENTESE_FECHA)))
                add(avancar().lexema, criarNo<BooleanNode>(true));
            else
            {
                if (content)
                    throw std::runtime_error("UIAttributeError: apenas um conteudo posicional em " + type + ".");
                content = expressao();
            }
            if (!aceitar(TokenType::VIRGULA))
                break;
        }
        consumir(TokenType::PARENTESE_FECHA, "Esperado ')' apos atributos de UI.");
    }
    if (aceitar(TokenType::ATRIBUICAO))
    {
        if (content)
            throw std::runtime_error("UIElementError: conteudo duplicado em " + type + ".");
        content = expressao();
    }
    if (content && !definition.allowsText)
        throw std::runtime_error("UIElementError: '" + type + "' nao aceita conteudo textual.");
    std::vector<UIElementNode *> children;
    if (verificar(TokenType::CHAVE_ABRE))
    {
        if (!definition.allowsChildren)
            throw std::runtime_error("UIElementError: '" + type + "' nao aceita elementos filhos.");
        avancar();
        while (!verificar(TokenType::CHAVE_FECHA) && !terminou())
        {
            auto *child = uiElement();
            if (!definition.allowedChildren.empty() && !definition.allowedChildren.count(child->elementType))
                throw std::runtime_error("UIElementError: '" + child->elementType + "' nao pode ser filho de " + type + ".");
            children.push_back(child);
            aceitar(TokenType::VIRGULA);
            aceitar(TokenType::PONTO_VIRGULA);
        }
        consumir(TokenType::CHAVE_FECHA, "Esperado '}' apos " + type + ".");
    }
    return criarNo<UIElementNode>(type, content, std::move(attributes), std::move(children));
}

ObjectNode *Parser::styleObject()
{
    struct Guard
    {
        size_t &depth;
        explicit Guard(size_t &value) : depth(value)
        {
            if (++depth > 128)
            {
                --depth;
                throw std::runtime_error("StylePropertyError: estilo excede 128 niveis.");
            }
        }
        ~Guard() { --depth; }
    } guard(profundidade);
    consumir(TokenType::CHAVE_ABRE, "Esperado '{' no estilo.");
    std::vector<std::pair<std::string, ASTNode *>> properties;
    while (!verificar(TokenType::CHAVE_FECHA) && !terminou())
    {
        const Token key = avancar();
        ASTNode *value = nullptr;
        if (verificar(TokenType::CHAVE_ABRE))
            value = styleObject();
        else if (aceitar(TokenType::ATRIBUICAO) || aceitar(TokenType::DOIS_PONTOS))
        {
            bool colorValue = false;
            try { colorValue = StyleSchema::resolve(key.lexema).kind == StyleSchema::Kind::Color; }
            catch (const std::runtime_error &) { }
            struct ColorContext
            {
                size_t &depth;
                bool active;
                explicit ColorContext(size_t &value, bool enabled) : depth(value), active(enabled) { if (active) ++depth; }
                ~ColorContext() { if (active) --depth; }
            } colorContext(contextoValorCor, colorValue);
            value = expressao();
        }
        else if (aceitar(TokenType::PARENTESE_ABRE))
        {
            bool colorValue = false;
            try { colorValue = StyleSchema::resolve(key.lexema).kind == StyleSchema::Kind::Color; }
            catch (const std::runtime_error &) { }
            struct ColorContext
            {
                size_t &depth;
                bool active;
                explicit ColorContext(size_t &value, bool enabled) : depth(value), active(enabled) { if (active) ++depth; }
                ~ColorContext() { if (active) --depth; }
            } colorContext(contextoValorCor, colorValue);
            value = expressao();
            consumir(TokenType::PARENTESE_FECHA, "Esperado ')' apos valor de estilo.");
        }
        else
            throw std::runtime_error("StylePropertyError: esperado '= valor' apos '" + key.lexema + "'.");
        properties.push_back({key.lexema, value});
        if (!aceitar(TokenType::VIRGULA) && !aceitar(TokenType::PONTO_VIRGULA) &&
            value->tipo != NodeType::OBJECT && !verificar(TokenType::CHAVE_FECHA) && atual().linhaInicio <= anterior().linha)
            throw std::runtime_error("StylePropertyError: separe propriedades por linha, ',' ou ';'.");
    }
    consumir(TokenType::CHAVE_FECHA, "Esperado '}' apos estilo.");
    return criarNo<ObjectNode>(properties);
}

StyleBlockNode *Parser::styleBlock()
{
    consumir(TokenType::CHAVE_ABRE, "Esperado '{' no bloco de estilo.");
    std::vector<ASTNode *> statements;
    while (!verificar(TokenType::CHAVE_FECHA) && !terminou())
    {
        if (verificar(TokenType::IF))
        {
            statements.push_back(styleConditional());
        }
        else if ((verificar(TokenType::IDENTIFICADOR) || Keywords::existe(atual().lexema)) &&
                 (proximo(TokenType::DOIS_PONTOS) || proximo(TokenType::ATRIBUICAO) ||
                  proximo(TokenType::PARENTESE_ABRE) || proximo(TokenType::CHAVE_ABRE)))
        {
            const Token key = avancar();
            ASTNode *value = nullptr;
            const bool context = key.lexema == "terminal" || key.lexema == "jlshell" || key.lexema == "ui" ||
                                 key.lexema == "hover" || key.lexema == "focus" || key.lexema == "foco" ||
                                 key.lexema == "active" || key.lexema == "ativo";
            if (context && verificar(TokenType::CHAVE_ABRE))
            {
                // Context declarations share the V2 object grammar and schema.
                value = styleObject();
                const std::string canonicalContext = key.lexema == "jlshell" ? "terminal" :
                    key.lexema == "foco" ? "focus" : key.lexema == "ativo" ? "active" : key.lexema;
                validateStyleObjectContext(value, canonicalContext == "hover" || canonicalContext == "focus" ||
                                             canonicalContext == "active" ? "ui" : canonicalContext);
            }
            else
            {
                if (!aceitar(TokenType::DOIS_PONTOS) && !aceitar(TokenType::ATRIBUICAO) &&
                    !aceitar(TokenType::PARENTESE_ABRE))
                    throw std::runtime_error("StylePropertyError: esperado ':' ou '= valor' após '" + key.lexema + "'.");
                const bool parenthesized = anterior().tipo == TokenType::PARENTESE_ABRE;
                bool colorValue = false;
                try { colorValue = StyleSchema::resolve(key.lexema).kind == StyleSchema::Kind::Color; }
                catch (const std::runtime_error &) { }
                struct ColorContext
                {
                    size_t &depth;
                    bool active;
                    explicit ColorContext(size_t &value, bool enabled) : depth(value), active(enabled) { if (active) ++depth; }
                    ~ColorContext() { if (active) --depth; }
                } colorContext(contextoValorCor, colorValue);
                if ((key.lexema == "efeito" || key.lexema == "effect") && verificar(TokenType::IDENTIFICADOR))
                    value = criarNo<StringNode>(avancar().lexema);
                else
                    value = expressao();
                if (parenthesized)
                    consumir(TokenType::PARENTESE_FECHA, "Esperado ')' após valor de estilo.");
            }
            validateStyleLiteral(key.lexema, value);
            statements.push_back(criarNo<StylePropertyNode>(key.lexema, value, key.linha, key.coluna));
        }
        else
        {
            ASTNode *statement = declaracao();
            if (statement->tipo != NodeType::VARIABLE && statement->tipo != NodeType::FUNCTION)
                throw std::runtime_error("StyleContextError: dentro de style só são permitidos propriedades, variáveis locais, funções auxiliares e se/senao.");
            statements.push_back(statement);
        }

        if (aceitar(TokenType::VIRGULA) || aceitar(TokenType::PONTO_VIRGULA) || verificar(TokenType::CHAVE_FECHA))
            continue;
        if (!terminou() && atual().linhaInicio <= anterior().linha)
            throw std::runtime_error("StylePropertyError: separe propriedades por linha, ',' ou ';'.");
    }
    consumir(TokenType::CHAVE_FECHA, "Esperado '}' no fim do bloco de estilo.");
    return criarNo<StyleBlockNode>(std::move(statements));
}

ASTNode *Parser::styleConditional()
{
    const bool portuguese = estruturaPortugues(TokenType::IF);
    consumir(TokenType::PARENTESE_ABRE, "Esperado '(' após if/se no bloco de estilo.");
    ASTNode *condition = expressaoCondicional();
    consumir(TokenType::PARENTESE_FECHA, "Esperado ')' após condição do estilo.");
    ASTNode *yes = styleBlock();
    ASTNode *no = nullptr;
    if (verificar(TokenType::ELSE))
    {
        const Token branch = avancar();
        if (portuguese && branch.lexema != "senao")
            throw std::runtime_error("Use 'senao' com 'se'.");
        if (!portuguese && branch.lexema != "else")
            throw std::runtime_error("Use 'else' com 'if'.");
        no = styleBlock();
    }
    return criarNo<IfNode>(condition, yes, no);
}

ASTNode *Parser::windowStyle()
{
    // A brace following the selector name distinguishes a sheet from legacy properties.
    const auto first = indice + 1;
    const bool sheet = first < tokens.size() &&
                       (tokens[first].tipo == TokenType::PONTO || tokens[first].tipo == TokenType::HASH ||
                        (first + 1 < tokens.size() && tokens[first + 1].tipo == TokenType::CHAVE_ABRE) ||
                        (first + 3 < tokens.size() && tokens[first + 1].tipo == TokenType::DOIS_PONTOS &&
                         tokens[first + 3].tipo == TokenType::CHAVE_ABRE));
    if (!sheet)
        return styleObject();
    consumir(TokenType::CHAVE_ABRE, "Esperado '{' na folha de estilos.");
    std::vector<StyleSheetNode::Rule> rules;
    while (!verificar(TokenType::CHAVE_FECHA) && !terminou())
    {
        auto kind = StyleSheetNode::SelectorKind::Element;
        Token selectorStart = atual();
        std::string selectorPrefix;
        if (aceitar(TokenType::PONTO))
        {
            kind = StyleSheetNode::SelectorKind::Class;
            selectorPrefix = ".";
        }
        else if (aceitar(TokenType::HASH))
        {
            kind = StyleSheetNode::SelectorKind::Id;
            selectorPrefix = "#";
        }
        if (terminou() || (atual().tipo != TokenType::IDENTIFICADOR &&
                           !Keywords::existe(atual().lexema) &&
                           !(kind == StyleSheetNode::SelectorKind::Element && UIElements::find(atual().lexema))))
        {
            const Token unexpected = atual();
            throwStyleSelectorError(selectorStart, selectorPrefix, unexpected,
                                    "UIStyleSelectorError: nome de seletor ausente ou invalido.",
                                    "Apos o marcador de classe/ID ou seletor de elemento foi encontrado " +
                                        styleTokenDescription(unexpected) + ".",
                                    "Informe um nome de seletor valido, por exemplo .card-purple, #chat-input ou button, seguido de '{'.");
        }
        const Token selector = avancar();
        std::string name = selector.lexema;
        if (kind == StyleSheetNode::SelectorKind::Class || kind == StyleSheetNode::SelectorKind::Id)
        {
            while (aceitar(TokenType::MENOS))
            {
                if (terminou() || (atual().tipo != TokenType::IDENTIFICADOR && !Keywords::existe(atual().lexema)))
                {
                    const Token unexpected = atual();
                    throwStyleSelectorError(selectorStart, selectorPrefix + name + "-", unexpected,
                                            "UIStyleSelectorError: esperado um segmento de nome apos '-'.",
                                            "O hifen foi tokenizado como operador MENOS e, neste contexto, precisa ligar dois segmentos do seletor.",
                                            "Complete o nome apos o hifen, como .card-purple ou #chat-input.");
                }
                name += "-" + avancar().lexema;
            }
        }
        else
            name = UIElements::require(name).canonicalName;
        const std::string fullSelector = selectorPrefix + name;
        std::string pseudo;
        if (aceitar(TokenType::DOIS_PONTOS))
        {
            pseudo = avancar().lexema;
            if (pseudo == "foco") pseudo = "focus";
            if (pseudo == "ativo") pseudo = "active";
            if (pseudo == "desabilitado") pseudo = "disabled";
            if (pseudo != "hover" && pseudo != "focus" && pseudo != "active" && pseudo != "disabled")
                throw std::runtime_error("UIStyleSelectorError: pseudoestado nao suportado '" + pseudo + "'.");
        }
        if (!verificar(TokenType::CHAVE_ABRE))
        {
            const Token unexpected = atual();
            throwStyleSelectorError(selectorStart, fullSelector + (pseudo.empty() ? "" : ":" + pseudo), unexpected,
                                    "UIStyleSelectorError: esperado '{' apos seletor.",
                                    "O seletor foi lido como '" + fullSelector +
                                        (pseudo.empty() ? "" : ":" + pseudo) + "', mas o proximo token e " +
                                        styleTokenDescription(unexpected) + ".",
                                    "Inicie o bloco do seletor com '{' e declare as propriedades dentro dele.");
        }
        rules.push_back({kind, name, styleObject(), pseudo});
        aceitar(TokenType::VIRGULA);
        aceitar(TokenType::PONTO_VIRGULA);
    }
    consumir(TokenType::CHAVE_FECHA, "Esperado '}' apos folha de estilos.");
    return criarNo<StyleSheetNode>(std::move(rules));
}
