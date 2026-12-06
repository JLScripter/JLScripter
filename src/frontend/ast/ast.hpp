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
    STYLE_LENGTH,
    COLOR,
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

    BLOCK,

    IF,
    WHILE,
    FOR,
    CASE,
    SWITCH,

    BREAK,
    CONTINUE,
    UI_ELEMENT,
    TRY,
    AWAIT, THROW,
    STYLE_SHEET,
    STYLE_BLOCK,
    STYLE_PROPERTY,
    PIPELINE,
    EXTRACT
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

struct PipelineStage {
    ASTNode *target;
    int line, column;
};
class PipelineNode final : public ASTNode {
public:
    ASTNode *input;
    std::vector<PipelineStage> stages;
    explicit PipelineNode(ASTNode *value) : ASTNode(NodeType::PIPELINE), input(value) {}
};
class ExtractNode final : public ASTNode {
public:
    bool object;
    std::vector<std::string> names;
    ASTNode *source;
    int line, column;
    ExtractNode(bool object, std::vector<std::string> names, ASTNode *source, int line, int column)
        : ASTNode(NodeType::EXTRACT), object(object), names(std::move(names)), source(source), line(line), column(column) {}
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

class ColorNode : public ASTNode
{
public:
    std::string valor;
    explicit ColorNode(std::string value) : ASTNode(NodeType::COLOR), valor(std::move(value)) {}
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

class StyleLengthNode : public ASTNode
{
public:
    ASTNode *quantidade;
    std::string unidade;
    StyleLengthNode(ASTNode *value, std::string unit)
        : ASTNode(NodeType::STYLE_LENGTH), quantidade(value), unidade(std::move(unit)) {}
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

class CaseNode : public ASTNode
{
public:
    std::vector<ASTNode *> valores;

    BlockNode *corpo;

    bool padrao;

    CaseNode(
        const std::vector<ASTNode *> &valores,
        BlockNode *corpo,
        bool padrao = false)
        : ASTNode(NodeType::CASE),
          valores(valores),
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

    std::vector<std::string> parametros;
    std::vector<ASTNode *> valoresPadrao;
    bool asynchronous = false;

    ASTNode *corpo;

    FunctionNode(
        const std::string &nome,
        const std::vector<std::string> &parametros,
        ASTNode *corpo,
        const std::vector<ASTNode *> &valoresPadrao = {});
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

// Nó contextual da gramática app.ui({ div { text = ... } }).
class UIElementNode : public ASTNode
{
public:
    struct Attribute { std::string name; ASTNode *value; };
    std::string elementType;
    ASTNode *value;
    std::vector<Attribute> attributes;
    std::vector<UIElementNode *> children;
    UIElementNode(std::string type, ASTNode *content, std::vector<Attribute> attrs, std::vector<UIElementNode *> nodes)
        : ASTNode(NodeType::UI_ELEMENT), elementType(std::move(type)), value(content), attributes(std::move(attrs)), children(std::move(nodes)) {}
};

class StyleSheetNode : public ASTNode
{
public:
    enum class SelectorKind { Element, Class, Id };
    struct Rule { SelectorKind kind; std::string name; ObjectNode* declarations; std::string pseudo = {}; };
    std::vector<Rule> rules;
    explicit StyleSheetNode(std::vector<Rule> values)
        : ASTNode(NodeType::STYLE_SHEET), rules(std::move(values)) {}
};

// A style block reuses ordinary JLScript control-flow nodes. Properties are
// the only contextual statement; nested se/if branches remain regular IfNodes.
class StyleBlockNode : public ASTNode
{
public:
    std::vector<ASTNode *> statements;
    explicit StyleBlockNode(std::vector<ASTNode *> values)
        : ASTNode(NodeType::STYLE_BLOCK), statements(std::move(values)) {}
};

class StylePropertyNode : public ASTNode
{
public:
    std::string name;
    ASTNode *value;
    std::size_t line;
    std::size_t column;
    StylePropertyNode(std::string property, ASTNode *expression, std::size_t sourceLine, std::size_t sourceColumn)
        : ASTNode(NodeType::STYLE_PROPERTY), name(std::move(property)), value(expression),
          line(sourceLine), column(sourceColumn) {}
};

class TryNode : public ASTNode
{
public:
    ASTNode *body;
    std::string errorName;
    ASTNode *handler;
    ASTNode *finalizer;

    TryNode(ASTNode *body, std::string errorName, ASTNode *handler, ASTNode *finalizer)
        : ASTNode(NodeType::TRY), body(body), errorName(std::move(errorName)),
          handler(handler), finalizer(finalizer) {}
};

class FunctionExpressionNode : public ASTNode
{
public:
    std::vector<std::string> parametros;
    std::vector<ASTNode *> valoresPadrao;
    bool asynchronous = false;
    ASTNode* corpo;

    FunctionExpressionNode(const std::vector<std::string>& parametros, ASTNode* corpo,
                           const std::vector<ASTNode *>& valoresPadrao = {});
};

class AwaitNode : public ASTNode
{
public:
    ASTNode *value;
    explicit AwaitNode(ASTNode *expression):ASTNode(NodeType::AWAIT),value(expression){}
};
class ThrowNode : public ASTNode
{
public:
    ASTNode *value;
    explicit ThrowNode(ASTNode *expression):ASTNode(NodeType::THROW),value(expression){}
};
#endif
