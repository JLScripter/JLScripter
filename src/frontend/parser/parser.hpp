#pragma once

#include "frontend/lexer/keywords.hpp"
#include <initializer_list>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include <stdexcept>

#include "frontend/lexer/token.hpp"
#include "frontend/ast/ast.hpp"
#include "diagnostics/runtime_error.hpp"

class Parser
{
public:
    explicit Parser(const std::vector<Token> &tokens);

    std::vector<ASTNode *> analisar();
    std::vector<std::unique_ptr<ASTNode>> liberarNos();

private:
    //=====================================
    // Estado
    //=====================================

    std::vector<Token> tokens;
    size_t indice = 0;
    size_t profundidade = 0;
    size_t profundidadeUnaria = 0;
    size_t profundidadeAtribuicao = 0;
    size_t profundidadeEstrutural = 0;
    size_t contextoValorCor = 0;
    bool contextoFonteExtracao = false;
    bool contextoCondicional = false;
    ASTNode *expressaoCondicional();
    size_t contextoFuncao = 0, contextoLoop = 0, contextoSwitch = 0;
    struct ControlContext
    {
        enum Kind { Function, Loop, Switch };
        Parser &parser;
        size_t function, loop, selection;
        bool conditional;
        ControlContext(Parser &owner, Kind kind)
            : parser(owner), function(owner.contextoFuncao), loop(owner.contextoLoop), selection(owner.contextoSwitch), conditional(owner.contextoCondicional)
        {
            if (kind == Function)
            {
                ++parser.contextoFuncao;
                parser.contextoLoop = parser.contextoSwitch = 0;
                parser.contextoCondicional = false;
            }
            else if (kind == Loop) ++parser.contextoLoop;
            else ++parser.contextoSwitch;
        }
        ~ControlContext()
        {
            parser.contextoFuncao = function;
            parser.contextoLoop = loop;
            parser.contextoSwitch = selection;
            parser.contextoCondicional = conditional;
        }
    };
    struct RecursionGuard
    {
        size_t &depth;
        explicit RecursionGuard(size_t &value) : depth(value)
        {
            // Leave stack headroom for constructing and unwinding diagnostics.
            // Each nested expression traverses several precedence functions.
            if (++depth > 256)
            {
                --depth;
                throw JLRuntimeError(JLErrorCode::SYNTAX, "Expressoes excedem o limite seguro de 256 niveis.", "parser");
            }
        }
        ~RecursionGuard() { --depth; }
    };
    std::vector<std::unique_ptr<ASTNode>> nos;

    template <typename T, typename... Args>
    T *criarNo(Args&&... args)
    {
        auto node = std::make_unique<T>(std::forward<Args>(args)...);
        T *pointer = node.get();
        nos.push_back(std::move(node));
        return pointer;
    }

    //=====================================
    // Navegação
    //=====================================

    Token &atual();
    Token &anterior();

    bool terminou();

    Token avancar();

    bool verificar(TokenType tipo);

    bool proximo(TokenType tipo);

    bool aceitar(TokenType tipo);

    bool match(std::initializer_list<TokenType> tipos);

    bool palavraAnterior(const std::string& palavra);

    bool estruturaPortugues(TokenType tipo);

    Token consumir(
        TokenType tipo,
        const std::string &mensagem = "");

    void sincronizar();

    void validarIdioma(
    bool portugues,
    const Token& token,
    const std::string& ingles,
    const std::string& portuguesLexema);

    //=====================================
    // Declarações
    //=====================================

    bool contextual(TokenType type) { return verificar(TokenType::IDENTIFICADOR) && Keywords::contextual(atual().lexema,type); }
    ASTNode *declaracao();

    ASTNode *variavel();
    ASTNode *extracao();

    ASTNode *funcao();

    ASTNode *importar();
    ASTNode *objetoNomeado();
    ASTNode *funcaoAnonima();
    void parametrosDaFuncao(
        std::vector<std::string> &parametros,
        std::vector<ASTNode *> &valoresPadrao);

    ASTNode *retorno();

    ASTNode *expressionStatement();

    //=====================================
    // Statements
    //=====================================

    ASTNode *statement();

    ASTNode *bloco();

    ASTNode *condicional();

    ASTNode *enquanto();

    ASTNode *para();

    ASTNode *switchStatement();
    ASTNode *tryStatement();

    ASTNode *retornar();

    ASTNode *breakStatement();

    ASTNode *continueStatement();

    //=====================================
    // Expressões
    //=====================================

    ASTNode *expressao();

    ASTNode *atribuicao();

    ASTNode *logicoOu();

    ASTNode *logicoE();

    ASTNode *igualdade();
    ASTNode *pipeline();

    ASTNode *comparacao();
    ASTNode *deslocamento();

    ASTNode *termo();

    ASTNode *fator();

    ASTNode *duracao();

    ASTNode *unario();

    ASTNode *chamada();

    void argumentosDaChamada(
        std::vector<ASTNode *> &posicionais,
        std::vector<NamedArgumentNode *> &nomeados);

    ASTNode *primario();
    UIElementNode *uiRoot();
    UIElementNode *uiElement();
    ObjectNode *styleObject();
    ASTNode *musicBlock(unsigned depth = 0);
    StyleBlockNode *styleBlock();
    ASTNode *styleConditional();
    ASTNode *windowStyle();
};
