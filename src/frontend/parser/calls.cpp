#include "frontend/parser/parser.hpp"
#include "frontend/lexer/keywords.hpp"

#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

namespace
{
    const std::unordered_map<std::string, std::string> ptParaEn = {
        {"tempo", "time"}, {"arquivo", "file"}, {"pasta", "folder"}, {"janela", "window"}, {"teclado", "keyboard"}, {"rede", "network"}, {"processo", "process"}, {"abrir", "open"}, {"fechar", "close"}, {"criar", "create"}, {"ler", "read"}, {"escrever", "type"}, {"apagar", "delete"}, {"existe", "exists"}, {"raiz", "sqrt"}, {"conversa", "chat"}, {"codigo", "code"}, {"traducao", "translate"}, {"imagem", "image"}, {"pesquisa", "search"}, {"documento", "document"}, {"projeto", "project"}, {"perguntar", "ask"}, {"responder", "reply"}, {"historico", "history"}, {"limpar", "clear"}, {"nova", "new"}, {"criar", "create"}, {"corrigir", "fix"}, {"refatorar", "refactor"}, {"otimizar", "optimize"}, {"documentar", "docs"}, {"explicar", "explain"}};
    const std::unordered_map<std::string, std::string> enParaPt = {
        {"time", "tempo"}, {"file", "arquivo"}, {"folder", "pasta"}, {"window", "janela"}, {"keyboard", "teclado"}, {"network", "rede"}, {"process", "processo"}, {"open", "abrir"}, {"close", "fechar"}, {"create", "criar"}, {"read", "ler"}, {"write", "escrever"}, {"delete", "apagar"}, {"exists", "existe"}, {"sqrt", "raiz"}, {"chat", "conversa"}, {"code", "codigo"}, {"translate", "traducao"}, {"image", "imagem"}, {"search", "pesquisa"}, {"document", "documento"}, {"project", "projeto"}, {"ask", "perguntar"}, {"reply", "responder"}, {"history", "historico"}, {"clear", "limpar"}, {"new", "nova"}, {"create", "criar"}, {"fix", "corrigir"}, {"refactor", "refatorar"}, {"optimize", "otimizar"}, {"docs", "documentar"}, {"explain", "explicar"}};
    std::string raiz(ASTNode *no)
    {
        if (no->tipo == NodeType::IDENTIFIER)
            return static_cast<IdentifierNode *>(no)->nome;
        if (no->tipo == NodeType::MEMBER)
            return raiz(static_cast<MemberNode *>(no)->objeto);
        if (no->tipo == NodeType::METHOD_CALL)
            return raiz(static_cast<MethodCallNode *>(no)->objeto);
        return "";
    }
    std::string grupoJlai(ASTNode *no)
    {
        if (no->tipo == NodeType::MEMBER)
        {
            auto *membro = static_cast<MemberNode *>(no);
            if (raiz(membro->objeto) == "jlai")
                return membro->nome;
            return grupoJlai(membro->objeto);
        }
        if (no->tipo == NodeType::METHOD_CALL)
            return grupoJlai(static_cast<MethodCallNode *>(no)->objeto);
        return "";
    }
    void validarIdiomaCadeia(ASTNode *cadeia, const Token &token)
    {
        const std::string inicio = raiz(cadeia);
        const std::string grupo = inicio == "jlai" ? grupoJlai(cadeia) : "";
        // math e a API matematica oficial possuem nomes historicos em portugues
        // (math.raiz, math.soma, ...). Ela nao deve ser tratada como uma cadeia
        // inglesa apenas pelo nome do namespace; isso contradizia a documentacao e
        // tornava exemplos validos impossiveis de executar.
        // Official module names are neutral: system.arquivo and system.file
        // are public aliases, just like math.raiz and math.sqrt.
        const bool ingles = inicio == "jlai" && enParaPt.count(grupo);
        const bool portugues = inicio == "jlai" && ptParaEn.count(grupo);
        if (!ingles && !portugues)
            return;
        const auto &contrario = ingles ? ptParaEn : enParaPt;
        const auto it = contrario.find(token.lexema);
        if (it == contrario.end())
            return;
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
    struct RestoreCondition { bool &state; bool old; ~RestoreCondition() { state = old; } } restore{contextoCondicional, contextoCondicional};
    contextoCondicional = false;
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

//=====================================
// CHAMADA DE FUNÇÃO
//=====================================

ASTNode *Parser::chamada()
{
    ASTNode *expr = primario();

    while (true)
    {
        if (expr->tipo == NodeType::IDENTIFIER &&
            static_cast<IdentifierNode *>(expr)->nome == "style" && verificar(TokenType::CHAVE_ABRE))
        {
            std::vector<ASTNode *> arguments{styleBlock()};
            expr = criarNo<CallNode>("style", arguments);
            continue;
        }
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
                argumentos.push_back(styleBlock());
            else
            {
                struct StyleArgumentColorContext
                {
                    size_t &depth;
                    bool active;
                    explicit StyleArgumentColorContext(size_t &value, bool enabled) : depth(value), active(enabled) { if (active) ++depth; }
                    ~StyleArgumentColorContext() { if (active) --depth; }
                } colorContext(contextoValorCor, id->nome == "style");
                argumentosDaChamada(argumentos, argumentosNomeados);
            }

            consumir(
                TokenType::PARENTESE_FECHA,
                "Esperado ')' após os argumentos.");

            if (id->nome == "style" && verificar(TokenType::CHAVE_ABRE))
                argumentos.push_back(styleBlock());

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
            if (!aceitar(TokenType::IDENTIFICADOR) && !aceitar(TokenType::CHAT) && !aceitar(TokenType::BREAK) && !aceitar(TokenType::CONTINUE) && !aceitar(TokenType::CATCH) && !aceitar(TokenType::FINALLY))
                throw std::runtime_error("Esperado nome do metodo.");
            metodo = anterior();
            validarIdiomaCadeia(expr, metodo);

            if (metodo.lexema == "fl" && verificar(TokenType::CHAVE_ABRE))
            {
                std::vector<ASTNode *> args{musicBlock()};
                expr = criarNo<MethodCallNode>(expr, metodo.lexema, args);
                continue;
            }
            if (metodo.lexema == "style" && verificar(TokenType::CHAVE_ABRE))
            {
                const auto first = indice + 1;
                const bool contextualValueStyle = first + 1 < tokens.size() &&
                    tokens[first + 1].tipo == TokenType::CHAVE_ABRE &&
                    (tokens[first].lexema == "terminal" || tokens[first].lexema == "jlshell" ||
                     tokens[first].lexema == "ui" || tokens[first].lexema == "hover" ||
                     tokens[first].lexema == "focus" || tokens[first].lexema == "foco" ||
                     tokens[first].lexema == "active" || tokens[first].lexema == "ativo");
                const bool sheet = !contextualValueStyle && first < tokens.size() &&
                    (tokens[first].tipo == TokenType::PONTO || tokens[first].tipo == TokenType::HASH ||
                     (first + 1 < tokens.size() && tokens[first + 1].tipo == TokenType::CHAVE_ABRE));
                ASTNode *style = sheet ? windowStyle() : static_cast<ASTNode *>(styleBlock());
                std::vector<ASTNode *> argumentos{style};
                expr = criarNo<MethodCallNode>(expr, metodo.lexema, argumentos);
                continue;
            }

            if (!aceitar(TokenType::PARENTESE_ABRE))
            {
                expr = criarNo<MemberNode>(expr, metodo.lexema);
                continue;
            }

            std::vector<ASTNode *> argumentos;
            std::vector<NamedArgumentNode *> argumentosNomeados;
            if ((metodo.lexema == "ui" || metodo.lexema == "uiAppend") && verificar(TokenType::CHAVE_ABRE))
                argumentos.push_back(uiRoot());
            else if (metodo.lexema == "style" && verificar(TokenType::CHAVE_ABRE))
                argumentos.push_back(windowStyle());
            else if ((metodo.lexema == "theme" || metodo.lexema == "tema") && raiz(expr) == "style" && verificar(TokenType::CHAVE_ABRE))
                argumentos.push_back(styleObject());
            else if ((metodo.lexema == "class" || metodo.lexema == "classe" || metodo.lexema == "type" ||
                      metodo.lexema == "tipo" || metodo.lexema == "id") &&
                     raiz(expr) == "style")
            {
                argumentos.push_back(expressao());
                consumir(TokenType::VIRGULA, "Esperado ',' antes do objeto de estilo.");
                argumentos.push_back(styleObject());
            }
            else
            {
                struct StyleNamedColorContext
                {
                    size_t &depth;
                    bool active;
                    explicit StyleNamedColorContext(size_t &value, bool enabled) : depth(value), active(enabled) { if (active) ++depth; }
                    ~StyleNamedColorContext() { if (active) --depth; }
                } colorContext(contextoValorCor, metodo.lexema == "style");
                argumentosDaChamada(argumentos, argumentosNomeados);
            }

            if (metodo.lexema == "style" && argumentos.empty() && !argumentosNomeados.empty())
            {
                std::vector<std::pair<std::string, ASTNode *>> properties;
                properties.reserve(argumentosNomeados.size());
                for (const auto *argument : argumentosNomeados)
                    properties.emplace_back(argument->nome, argument->valor);
                argumentos.push_back(criarNo<ObjectNode>(properties));
                argumentosNomeados.clear();
            }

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


// Preserve ordered children (including repeated samples) separately from named properties.
ASTNode *Parser::musicBlock(unsigned depth)
{
    if (depth > 24) throw std::runtime_error("MusicSyntaxError: limite de blocos musicais aninhados.");
    consumir(TokenType::CHAVE_ABRE, "Esperado '{' no bloco musical.");
    std::vector<std::pair<std::string, ASTNode *>> properties;
    std::unordered_set<std::string> keys;
    std::vector<ASTNode *> children;
    while (!verificar(TokenType::CHAVE_FECHA)) {
        const auto tag = consumir(TokenType::IDENTIFICADOR, "Esperado nome de propriedade ou elemento musical.");
        if (aceitar(TokenType::DOIS_PONTOS)) {
            if (!keys.insert(tag.lexema).second) throw std::runtime_error("MusicSyntaxError: propriedade duplicada: " + tag.lexema);
            properties.emplace_back(tag.lexema, expressao());
            if (!aceitar(TokenType::PONTO_VIRGULA) && !verificar(TokenType::CHAVE_FECHA))
                throw std::runtime_error("MusicSyntaxError: esperado ';' apos propriedade.");
            continue;
        }
        consumir(TokenType::PARENTESE_ABRE, "Esperado '(' no elemento musical.");
        auto *argument = expressao();
        consumir(TokenType::PARENTESE_FECHA, "Esperado ')' no elemento musical.");
        auto *body = musicBlock(depth+1);
        std::vector<std::pair<std::string, ASTNode *>> element{
            {"tag", criarNo<StringNode>(tag.lexema)}, {"argument", argument}, {"body", body}};
        children.push_back(criarNo<ObjectNode>(element));
        aceitar(TokenType::PONTO_VIRGULA);
    }
    avancar();
    std::vector<std::pair<std::string, ASTNode *>> block{
        {"properties", criarNo<ObjectNode>(properties)}, {"children", criarNo<ListNode>(children)}};
    return criarNo<ObjectNode>(block);
}
