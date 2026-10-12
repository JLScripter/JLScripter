#include "frontend/parser/parser.hpp"
#include "frontend/lexer/keywords.hpp"

#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

namespace
{
const std::unordered_map<std::string, std::string> ptParaEn = {
    {"tempo", "time"}, {"arquivo", "file"}, {"pasta", "folder"}, {"janela", "window"},
    {"teclado", "keyboard"}, {"rede", "network"}, {"processo", "process"},
    {"abrir", "open"}, {"fechar", "close"}, {"criar", "create"}, {"ler", "read"},
    {"escrever", "type"}, {"apagar", "delete"}, {"existe", "exists"}, {"raiz", "sqrt"},
    {"conversa", "chat"}, {"codigo", "code"}, {"traducao", "translate"}, {"imagem", "image"},
    {"pesquisa", "search"}, {"documento", "document"}, {"projeto", "project"}, {"perguntar", "ask"},
    {"responder", "reply"}, {"historico", "history"}, {"limpar", "clear"}, {"nova", "new"},
    {"criar", "create"}, {"corrigir", "fix"}, {"refatorar", "refactor"}, {"otimizar", "optimize"}, {"documentar", "docs"}, {"explicar", "explain"}
};
const std::unordered_map<std::string, std::string> enParaPt = {
    {"time", "tempo"}, {"file", "arquivo"}, {"folder", "pasta"}, {"window", "janela"},
    {"keyboard", "teclado"}, {"network", "rede"}, {"process", "processo"},
    {"open", "abrir"}, {"close", "fechar"}, {"create", "criar"}, {"read", "ler"},
    {"write", "escrever"}, {"delete", "apagar"}, {"exists", "existe"}, {"sqrt", "raiz"},
    {"chat", "conversa"}, {"code", "codigo"}, {"translate", "traducao"}, {"image", "imagem"},
    {"search", "pesquisa"}, {"document", "documento"}, {"project", "projeto"}, {"ask", "perguntar"},
    {"reply", "responder"}, {"history", "historico"}, {"clear", "limpar"}, {"new", "nova"},
    {"create", "criar"}, {"fix", "corrigir"}, {"refactor", "refatorar"}, {"optimize", "otimizar"}, {"docs", "documentar"}, {"explain", "explicar"}
};
std::string raiz(ASTNode* no)
{
    if (no->tipo == NodeType::IDENTIFIER) return static_cast<IdentifierNode*>(no)->nome;
    if (no->tipo == NodeType::MEMBER) return raiz(static_cast<MemberNode*>(no)->objeto);
    if (no->tipo == NodeType::METHOD_CALL) return raiz(static_cast<MethodCallNode*>(no)->objeto);
    return "";
}
std::string grupoJlai(ASTNode* no)
{
    if (no->tipo == NodeType::MEMBER)
    {
        auto* membro = static_cast<MemberNode*>(no);
        if (raiz(membro->objeto) == "jlai") return membro->nome;
        return grupoJlai(membro->objeto);
    }
    if (no->tipo == NodeType::METHOD_CALL) return grupoJlai(static_cast<MethodCallNode*>(no)->objeto);
    return "";
}
void validarIdiomaCadeia(ASTNode* cadeia, const Token& token)
{
    const std::string inicio = raiz(cadeia);
    const std::string grupo = inicio == "jlai" ? grupoJlai(cadeia) : "";
    // math e a API matematica oficial possuem nomes historicos em portugues
    // (math.raiz, math.soma, ...). Ela nao deve ser tratada como uma cadeia
    // inglesa apenas pelo nome do namespace; isso contradizia a documentacao e
    // tornava exemplos validos impossiveis de executar.
    const bool ingles = inicio == "system" || (inicio == "jlai" && enParaPt.count(grupo));
    const bool portugues = inicio == "sistema" || (inicio == "jlai" && ptParaEn.count(grupo));
    if (!ingles && !portugues) return;
    const auto& contrario = ingles ? ptParaEn : enParaPt;
    const auto it = contrario.find(token.lexema);
    if (it == contrario.end()) return;
    throw std::runtime_error("Erro de consistencia de idioma\n\nIdioma detectado: " + std::string(ingles ? "Ingles" : "Portugues") +
        "\n\nToken invalido: " + token.lexema + "\n\nA cadeia foi iniciada com '" + inicio +
        "', portanto use somente palavras em " + std::string(ingles ? "ingles" : "portugues") +
        ".\n\nSugestao: use '" + it->second + "'.");
}
}

void Parser::argumentosDaChamada(
    std::vector<ASTNode *> &posicionais,
    std::vector<NamedArgumentNode *> &nomeados)
{
    bool iniciouNomeados = false;
    std::unordered_set<std::string> nomes;
    if (verificar(TokenType::PARENTESE_FECHA))
        return;

    do
    {
        // A named-argument label is unambiguous before ':'/'='. Native APIs
        // may use a translated label such as 'para', also a loop keyword.
        // It is a label here, never a control-flow statement or expression.
        if ((verificar(TokenType::IDENTIFICADOR) || Keywords::existe(tokens[indice].lexema)) &&
            (proximo(TokenType::ATRIBUICAO) || proximo(TokenType::DOIS_PONTOS)))
        {
            iniciouNomeados = true;
            const Token nome = avancar();
            if (!aceitar(TokenType::ATRIBUICAO))
                consumir(TokenType::DOIS_PONTOS, "Esperado ':' após o nome do argumento.");
            if (!nomes.insert(nome.lexema).second)
                throw std::runtime_error("ArgumentError: o argumento '" + nome.lexema + "' foi informado mais de uma vez.");
            nomeados.push_back(criarNo<NamedArgumentNode>(nome.lexema, expressao()));
        }
        else
        {
            if (iniciouNomeados)
                throw std::runtime_error("ArgumentError: argumentos posicionais não podem aparecer depois de argumentos nomeados.");
            posicionais.push_back(expressao());
        }
    } while (aceitar(TokenType::VIRGULA));
}

UIElementNode *Parser::uiRoot()
{
    consumir(TokenType::CHAVE_ABRE, "Esperado '{' no início da interface.");
    std::vector<UIElementNode *> children;
    while (!verificar(TokenType::CHAVE_FECHA) && !terminou())
    {
        children.push_back(uiElement());
        aceitar(TokenType::VIRGULA);
        aceitar(TokenType::PONTO_VIRGULA);
    }
    consumir(TokenType::CHAVE_FECHA, "Esperado '}' no fim da interface.");
    if (children.empty()) throw std::runtime_error("UIElementError: a interface precisa de um div.");
    return criarNo<UIElementNode>("root", nullptr, std::vector<UIElementNode::Attribute>{}, std::move(children));
}

UIElementNode *Parser::uiElement()
{
    struct DepthGuard
    {
        size_t &value;
        explicit DepthGuard(size_t &depth) : value(depth)
        {
            if (++value > 128) { --value; throw std::runtime_error("UIElementError: aninhamento de div excede 128 níveis."); }
        }
        ~DepthGuard() { --value; }
    } guard(profundidade);
    // `switch` também é palavra-chave de controle da JLScript. Dentro da
    // gramática de UI, porém, representa o componente visual nativo. O
    // contexto já é inequivocamente uma árvore `app.ui({ ... })`, portanto
    // aceitar o token reservado aqui não interfere no switch statement.
    const Token type = verificar(TokenType::SWITCH)
        ? avancar()
        : consumir(TokenType::IDENTIFICADOR, "Esperado elemento de UI.");
    static const std::unordered_set<std::string> allowed = {
        "html", "body", "div", "section", "main", "header", "footer", "nav", "aside", "article",
        "h1", "h2", "h3", "h4", "h5", "h6", "p", "span", "label", "text", "small", "strong",
        "b", "em", "i", "u", "mark", "del", "ins", "sub", "sup", "blockquote", "pre", "code", "kbd", "samp",
        "br", "hr", "link", "a", "figure", "figcaption", "ul", "ol", "li", "dl", "dt", "dd",
        "form", "input", "textarea", "select", "option", "optgroup", "button", "btn", "checkbox", "radio",
        "fieldset", "legend", "output", "progress", "meter", "details", "summary", "dialog",
        "table", "caption", "colgroup", "col", "thead", "tbody", "tfoot", "tr", "th", "td",
        "card", "row", "column", "stack", "separator", "badge", "tooltip", "loading", "switch"};
    if (!allowed.count(type.lexema))
        throw std::runtime_error("UIElementError: elemento desconhecido '" + type.lexema + "'.");
    const std::string canonicalType = type.lexema == "btn" ? "button" : type.lexema;
    if ((canonicalType == "text" || canonicalType == "button") && aceitar(TokenType::ATRIBUICAO))
    {
        return criarNo<UIElementNode>(canonicalType, expressao(), std::vector<UIElementNode::Attribute>{}, std::vector<UIElementNode *>{});
    }
    if (verificar(TokenType::ATRIBUICAO))
        throw std::runtime_error("UIElementError: '" + canonicalType + "' não usa atribuição direta; use atributos entre parênteses.");

    ASTNode *content = nullptr;
    std::vector<UIElementNode::Attribute> attributes;
    static const std::unordered_set<std::string> booleanAttributes = {
        "disabled", "desabilitado", "required", "obrigatorio", "readonly", "somenteLeitura",
        "selected", "selecionado", "hidden", "oculto", "multiple", "multiplo",
        "autofocus", "focoAutomatico", "checked", "marcado", "open", "aberto"};
    if (aceitar(TokenType::PARENTESE_ABRE))
    {
        while (!verificar(TokenType::PARENTESE_FECHA))
        {
            if (verificar(TokenType::IDENTIFICADOR) && proximo(TokenType::ATRIBUICAO))
            {
                const std::string name = avancar().lexema;
                avancar();
                attributes.push_back({name, expressao()});
            }
            else if (verificar(TokenType::IDENTIFICADOR) &&
                     indice + 1 < tokens.size() &&
                     (tokens[indice + 1].tipo == TokenType::VIRGULA || tokens[indice + 1].tipo == TokenType::PARENTESE_FECHA) &&
                     booleanAttributes.count(atual().lexema))
            {
                attributes.push_back({avancar().lexema, criarNo<BooleanNode>(true)});
            }
            else
            {
                if (content) throw std::runtime_error("UIAttributeError: o elemento '" + canonicalType + "' aceita apenas um valor posicional.");
                content = expressao();
            }
            if (!aceitar(TokenType::VIRGULA)) break;
        }
        consumir(TokenType::PARENTESE_FECHA, "Esperado ')' após atributos de UI.");
    }

    std::vector<UIElementNode *> children;
    if (aceitar(TokenType::CHAVE_ABRE))
    {
        while (!verificar(TokenType::CHAVE_FECHA) && !terminou())
        {
            children.push_back(uiElement());
            aceitar(TokenType::VIRGULA);
            aceitar(TokenType::PONTO_VIRGULA);
        }
        consumir(TokenType::CHAVE_FECHA, "Esperado '}' após " + canonicalType + ".");
    }
    if (!content && children.empty() && attributes.empty() && canonicalType != "input" &&
        canonicalType != "textarea" && canonicalType != "select" && canonicalType != "checkbox" && canonicalType != "radio" &&
        canonicalType != "switch" && canonicalType != "br" && canonicalType != "hr" && canonicalType != "separator" &&
        canonicalType != "progress" && canonicalType != "meter")
        throw std::runtime_error("UIElementError: o elemento '" + canonicalType + "' precisa de conteúdo ou filhos.");
    return criarNo<UIElementNode>(canonicalType, content, std::move(attributes), std::move(children));
}

ObjectNode *Parser::styleObject()
{
    consumir(TokenType::CHAVE_ABRE, "Esperado '{' no estilo.");
    std::vector<std::pair<std::string, ASTNode *>> properties;
    while (!verificar(TokenType::CHAVE_FECHA) && !terminou())
    {
        const Token key = consumir(TokenType::IDENTIFICADOR, "Esperado propriedade de estilo.");
        ASTNode *value = nullptr;
        if (aceitar(TokenType::DOIS_PONTOS)) value = expressao();
        else if (aceitar(TokenType::PARENTESE_ABRE))
        {
            value = expressao();
            consumir(TokenType::PARENTESE_FECHA, "Esperado ')' após valor de " + key.lexema + ".");
        }
        else throw std::runtime_error("StylePropertyError: use '" + key.lexema + ": valor' ou '" + key.lexema + "(valor)'.");
        properties.push_back({key.lexema, value});
        if (!aceitar(TokenType::VIRGULA) && !verificar(TokenType::CHAVE_FECHA))
            throw std::runtime_error("Esperado ',' entre propriedades de estilo.");
    }
    consumir(TokenType::CHAVE_FECHA, "Esperado '}' após estilo.");
    return criarNo<ObjectNode>(properties);
}

//=====================================
// CHAMADA DE FUNÇÃO
//=====================================

ASTNode *Parser::chamada()
{
    ASTNode *expr = primario();

    while (true)
    {
        // chamada de função
        if (aceitar(TokenType::PARENTESE_ABRE))
        {
            if (expr->tipo != NodeType::IDENTIFIER)
            {
                throw std::runtime_error(
                    "Somente identificadores podem ser chamados.");
            }

            IdentifierNode *id =
                static_cast<IdentifierNode *>(expr);

            std::vector<ASTNode *> argumentos;
            std::vector<NamedArgumentNode *> argumentosNomeados;
            if (id->nome == "style" && verificar(TokenType::CHAVE_ABRE))
                argumentos.push_back(styleObject());
            else
                argumentosDaChamada(argumentos, argumentosNomeados);

            consumir(
                TokenType::PARENTESE_FECHA,
                "Esperado ')' após os argumentos.");

            expr = criarNo<CallNode>(
                id->nome,
                argumentos,
                argumentosNomeados);
        }
        else if (aceitar(TokenType::COLCHETE_ABRE))
        {
            ASTNode *indice = expressao();

            consumir(
                TokenType::COLCHETE_FECHA,
                "Esperado ']'.");

            expr = criarNo<IndexNode>(
                expr,
                indice);
        }
        else if (aceitar(TokenType::PONTO))
        {
            Token metodo = atual();
            if (!aceitar(TokenType::IDENTIFICADOR) && !aceitar(TokenType::CHAT) && !aceitar(TokenType::CONTINUE))
                throw std::runtime_error("Esperado nome do metodo.");
            metodo = anterior();
            /*
                "Esperado nome do método.");

            */
            validarIdiomaCadeia(expr, metodo);

            if (!aceitar(TokenType::PARENTESE_ABRE))
            {
                expr = criarNo<MemberNode>(expr, metodo.lexema);
                continue;
            }

            std::vector<ASTNode *> argumentos;
            std::vector<NamedArgumentNode *> argumentosNomeados;
            if (metodo.lexema == "ui" && verificar(TokenType::CHAVE_ABRE) &&
                indice + 2 < tokens.size() && tokens[indice + 1].tipo == TokenType::IDENTIFICADOR &&
                (tokens[indice + 2].tipo == TokenType::CHAVE_ABRE || tokens[indice + 2].tipo == TokenType::ATRIBUICAO ||
                 tokens[indice + 2].tipo == TokenType::PARENTESE_ABRE))
                argumentos.push_back(uiRoot());
            else if (metodo.lexema == "style" && verificar(TokenType::CHAVE_ABRE))
                argumentos.push_back(styleObject());
            else if ((metodo.lexema == "class" || metodo.lexema == "classe" || metodo.lexema == "type" ||
                      metodo.lexema == "tipo" || metodo.lexema == "id") && raiz(expr) == "style")
            {
                argumentos.push_back(expressao());
                consumir(TokenType::VIRGULA, "Esperado ',' antes do objeto de estilo.");
                argumentos.push_back(styleObject());
            }
            else
                argumentosDaChamada(argumentos, argumentosNomeados);

            consumir(
                TokenType::PARENTESE_FECHA,
                "Esperado ')'.");

            expr = criarNo<MethodCallNode>(
                expr,
                metodo.lexema,
                argumentos,
                argumentosNomeados);
        }

        // i++
        else if (aceitar(TokenType::INCREMENTO))
        {
            expr = criarNo<UnaryNode>(
                "++",
                expr);
        }

        // i--
        else if (aceitar(TokenType::DECREMENTO))
        {
            expr = criarNo<UnaryNode>(
                "--",
                expr);
        }

        else
        {
            break;
        }
    }

    return expr;
}
