#ifndef AST_HPP
#define AST_HPP

#include <string>
#include <vector>

//======================================
// TIPOS DE NÓ
//======================================

enum class NodeType
{
    NUMBER,
    DURATION,
    STRING,
    BOOLEAN,
    NULL_NODE,

    LIST,
    OBJECT,
    MEMBER,
    INDEX,
    METHOD_CALL,

    IDENTIFIER,
    VARIABLE,

    BINARY,
    UNARY,

    CALL,
    NAMED_ARGUMENT,

    FUNCTION,
    FUNCTION_EXPRESSION,
    RETURN,

    IMPORT,
    IMPORT_LIST,
    ALIAS_LIST,
    LIBRARY,
    API_LIBRARY,
    INFO,

    BLOCK,

    IF,
    WHILE,
    FOR,
    SWITCH,

    BREAK,
    CONTINUE
};
//======================================
// NÓ BASE
//======================================

class ASTNode
{
public:

    NodeType tipo;

    ASTNode(NodeType tipo);

    virtual ~ASTNode() = default;
};

//======================================
// LITERAIS
//======================================

class NumberNode : public ASTNode
{
public:
    double valor;

    NumberNode(double valor);
};

class StringNode : public ASTNode
{
public:
    std::string valor;

    StringNode(const std::string &valor);
};

class BooleanNode : public ASTNode
{
public:
    bool valor;

    BooleanNode(bool valor);
};

class NullNode : public ASTNode
{
public:
    NullNode();
};

//======================================
// LISTA
//======================================
class ListNode : public ASTNode
{
public:

    std::vector<ASTNode*> elementos;

    ListNode(
        const std::vector<ASTNode*>& elementos
    );
};

class MemberNode : public ASTNode
{
public:

    ASTNode* objeto;
    std::string nome;

    MemberNode(
        ASTNode* objeto,
        const std::string& nome
    );

};

//======================================
// IDENTIFICADOR
//======================================

class IdentifierNode : public ASTNode
{
public:
    std::string nome;

    IdentifierNode(const std::string &nome);
};

//======================================
// VARIÁVEL
//======================================

class VariableNode : public ASTNode
{
public:
    std::string palavra;
    std::string nome;

    ASTNode *valor;

    VariableNode(
        const std::string &palavra,
        const std::string &nome,
        ASTNode *valor);
};

//======================================
// EXPRESSÕES
//======================================

class BinaryNode : public ASTNode
{
public:
    std::string operador;

    ASTNode *esquerda;
    ASTNode *direita;

    BinaryNode(
        const std::string &operador,
        ASTNode *esquerda,
        ASTNode *direita);
};

class UnaryNode : public ASTNode
{
public:
    std::string operador;

    ASTNode *expressao;

    UnaryNode(
        const std::string &operador,
        ASTNode *expressao);
};

//======================================
// CHAMADA
//======================================

class NamedArgumentNode : public ASTNode
{
public:
    std::string nome;
    ASTNode *valor;

    NamedArgumentNode(const std::string &nome, ASTNode *valor);
};

class CallNode : public ASTNode
{
public:

    std::string nome;

    std::vector<ASTNode*> argumentos;
    std::vector<NamedArgumentNode*> argumentosNomeados;

    CallNode(
        const std::string& nome,
        const std::vector<ASTNode*>& argumentos,
        const std::vector<NamedArgumentNode*>& argumentosNomeados = {}
    );
};

class IndexNode : public ASTNode
{
public:

    ASTNode* objeto;
    ASTNode* indice;

    IndexNode(
        ASTNode* objeto,
        ASTNode* indice
    );
};

class MethodCallNode : public ASTNode
{
public:

    ASTNode *objeto;

    std::string metodo;

    std::vector<ASTNode *> argumentos;
    std::vector<NamedArgumentNode *> argumentosNomeados;

    MethodCallNode(
        ASTNode *objeto,
        const std::string &metodo,
        const std::vector<ASTNode *> &argumentos,
        const std::vector<NamedArgumentNode *> &argumentosNomeados = {});
};
    //======================================
    // IMPORT
    //======================================

class ImportNode : public ASTNode
    {
    public:
        std::string pacote;
        std::string apelido;

        ImportNode(
            const std::string& pacote,
            const std::string& apelido = "");
    };

class ImportListNode : public ASTNode
{
public:
    std::vector<ImportNode*> imports;
    explicit ImportListNode(const std::vector<ImportNode*>& imports);
};

class DurationNode : public ASTNode
{
public:
    ASTNode* quantidade;
    std::string unidade;

    DurationNode(ASTNode* quantidade, const std::string& unidade);
};

class AliasListNode : public ASTNode
{
public:
    std::vector<std::pair<std::string, std::string>> apelidos;
    explicit AliasListNode(const std::vector<std::pair<std::string, std::string>>& apelidos);
};

//======================================
// RETURN
//======================================

class ReturnNode : public ASTNode
{
public:
    ASTNode *valor;

    ReturnNode(
        ASTNode *valor);
};

class BreakNode : public ASTNode
{
public:

    BreakNode()
        : ASTNode(NodeType::BREAK)
    {
    }
};


class ContinueNode : public ASTNode
{
public:

    ContinueNode()
        : ASTNode(NodeType::CONTINUE)
    {
    }
};
//======================================
// BLOCO
//======================================

class BlockNode : public ASTNode
{
public:
    std::vector<ASTNode *> comandos;

    BlockNode(
        const std::vector<ASTNode *> &comandos);
};

//======================================
// IF
//======================================

class IfNode : public ASTNode
{
public:
    ASTNode *condicao;

    ASTNode *verdadeiro;

    ASTNode *falso;

    IfNode(
        ASTNode *condicao,
        ASTNode *verdadeiro,
        ASTNode *falso);
};

//======================================
// WHILE
//======================================

class WhileNode : public ASTNode
{
public:
    ASTNode *condicao;

    ASTNode *corpo;

    WhileNode(
        ASTNode *condicao,
        ASTNode *corpo);
};

//======================================
// FOR
//======================================

class ForNode : public ASTNode
{
public:
    ASTNode *inicializador;

    ASTNode *condicao;

    ASTNode *incremento;

    ASTNode *corpo;

    ForNode(
        ASTNode *inicializador,
        ASTNode *condicao,
        ASTNode *incremento,
        ASTNode *corpo);
};

class CaseNode
{
public:
    std::vector<ASTNode *> valores;

    BlockNode *corpo;

    bool padrao;

    CaseNode(
        const std::vector<ASTNode *> &valores,
        BlockNode *corpo,
        bool padrao = false)
        : valores(valores),
          corpo(corpo),
          padrao(padrao)
    {
    }
};

class SwitchNode : public ASTNode
{
public:
    ASTNode *expressao;
    std::vector<CaseNode *> casos;

    SwitchNode(
        ASTNode *expressao,
        const std::vector<CaseNode *> &casos)
        : ASTNode(NodeType::SWITCH),
          expressao(expressao),
          casos(casos)
    {
    }
};

//======================================
// FUNÇÃO
//======================================

class FunctionNode : public ASTNode
{
public:
    std::string nome;
    bool privado = false;

    std::vector<std::string> parametros;
    std::vector<ASTNode *> valoresPadrao;

    ASTNode *corpo;

    FunctionNode(
        const std::string &nome,
        const std::vector<std::string> &parametros,
        ASTNode *corpo,
        const std::vector<ASTNode *> &valoresPadrao = {});
};

class InfoNode : public ASTNode
{
public:
    std::vector<std::pair<std::string, ASTNode*>> propriedades;
    explicit InfoNode(const std::vector<std::pair<std::string, ASTNode*>>& propriedades);
};

class LibraryNode : public ASTNode
{
public:
    std::string nome;
    std::string baseUrl;
    std::vector<std::pair<std::string, ASTNode*>> headers;
    std::vector<FunctionNode*> funcoes;
    bool api;

    LibraryNode(const std::string& nome, const std::string& baseUrl,
        const std::vector<std::pair<std::string, ASTNode*>>& headers,
        const std::vector<FunctionNode*>& funcoes, bool api);
};

// Objeto literal: { nome: "Lucas", idade: 19 }
class ObjectNode : public ASTNode
{
public:
    std::vector<std::pair<std::string, ASTNode*>> propriedades;

    explicit ObjectNode(
        const std::vector<std::pair<std::string, ASTNode*>>& propriedades
    );
};

class FunctionExpressionNode : public ASTNode
{
public:
    std::vector<std::string> parametros;
    std::vector<ASTNode *> valoresPadrao;
    ASTNode* corpo;

    FunctionExpressionNode(const std::vector<std::string>& parametros, ASTNode* corpo,
                           const std::vector<ASTNode *>& valoresPadrao = {});
};

#endif
