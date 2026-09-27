#include "parser.hpp"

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
        if (verificar(TokenType::IDENTIFICADOR) && proximo(TokenType::ATRIBUICAO))
        {
            iniciouNomeados = true;
            const Token nome = avancar();
            consumir(TokenType::ATRIBUICAO, "Esperado '=' após o nome do argumento.");
            if (!nomes.insert(nome.lexema).second)
                throw std::runtime_error("ArgumentError: o argumento '" + nome.lexema + "' foi informado mais de uma vez.");
            nomeados.push_back(new NamedArgumentNode(nome.lexema, expressao()));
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
            argumentosDaChamada(argumentos, argumentosNomeados);

            consumir(
                TokenType::PARENTESE_FECHA,
                "Esperado ')' após os argumentos.");

            expr = new CallNode(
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

            expr = new IndexNode(
                expr,
                indice);
        }
        else if (aceitar(TokenType::PONTO))
        {
            Token metodo = atual();
            if (!aceitar(TokenType::IDENTIFICADOR) && !aceitar(TokenType::CHAT) && !aceitar(TokenType::INFO) && !aceitar(TokenType::API_TIPO))
                throw std::runtime_error("Esperado nome do metodo.");
            metodo = anterior();
            /*
                "Esperado nome do método.");

            */
            validarIdiomaCadeia(expr, metodo);

            if (!aceitar(TokenType::PARENTESE_ABRE))
            {
                expr = new MemberNode(expr, metodo.lexema);
                continue;
            }

            std::vector<ASTNode *> argumentos;
            std::vector<NamedArgumentNode *> argumentosNomeados;
            argumentosDaChamada(argumentos, argumentosNomeados);

            consumir(
                TokenType::PARENTESE_FECHA,
                "Esperado ')'.");

            expr = new MethodCallNode(
                expr,
                metodo.lexema,
                argumentos,
                argumentosNomeados);
        }

        // i++
        else if (aceitar(TokenType::INCREMENTO))
        {
            expr = new UnaryNode(
                "++",
                expr);
        }

        // i--
        else if (aceitar(TokenType::DECREMENTO))
        {
            expr = new UnaryNode(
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
