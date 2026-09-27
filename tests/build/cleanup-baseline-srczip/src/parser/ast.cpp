#include "ast.hpp"

//======================================
// ASTNode
//======================================

ASTNode::ASTNode(NodeType tipo)
    : tipo(tipo)
{
}

//======================================
// NumberNode
//======================================

NumberNode::NumberNode(double valor)
    : ASTNode(NodeType::NUMBER),
      valor(valor)
{
}

//======================================
// StringNode
//======================================

StringNode::StringNode(const std::string& valor)
    : ASTNode(NodeType::STRING),
      valor(valor)
{
}

//======================================
// BooleanNode
//======================================

BooleanNode::BooleanNode(bool valor)
    : ASTNode(NodeType::BOOLEAN),
      valor(valor)
{
}

//======================================
// NullNode
//======================================

NullNode::NullNode()
    : ASTNode(NodeType::NULL_NODE)
{
}

DurationNode::DurationNode(ASTNode* quantidade, const std::string& unidade)
    : ASTNode(NodeType::DURATION), quantidade(quantidade), unidade(unidade)
{
}

ObjectNode::ObjectNode(
    const std::vector<std::pair<std::string, ASTNode*>>& propriedades
)
    : ASTNode(NodeType::OBJECT), propriedades(propriedades)
{
}

//======================================
// IdentifierNode
//======================================

IdentifierNode::IdentifierNode(
    const std::string& nome
)
    : ASTNode(NodeType::IDENTIFIER),
      nome(nome)
{
}

//======================================
// VariableNode
//======================================

VariableNode::VariableNode(
    const std::string& palavra,
    const std::string& nome,
    ASTNode* valor
)
    : ASTNode(NodeType::VARIABLE),
      palavra(palavra),
      nome(nome),
      valor(valor)
{
}

//======================================
// BinaryNode
//======================================

BinaryNode::BinaryNode(
    const std::string& operador,
    ASTNode* esquerda,
    ASTNode* direita
)
    : ASTNode(NodeType::BINARY),
      operador(operador),
      esquerda(esquerda),
      direita(direita)
{
}

//======================================
// UnaryNode
//======================================

UnaryNode::UnaryNode(
    const std::string& operador,
    ASTNode* expressao
)
    : ASTNode(NodeType::UNARY),
      operador(operador),
      expressao(expressao)
{
}

//======================================
// CallNode
//======================================

CallNode::CallNode(
    const std::string& nome,
    const std::vector<ASTNode*>& argumentos,
    const std::vector<NamedArgumentNode*>& argumentosNomeados
)
    : ASTNode(NodeType::CALL),
      nome(nome),
      argumentos(argumentos),
      argumentosNomeados(argumentosNomeados)
{
}

NamedArgumentNode::NamedArgumentNode(const std::string &nome, ASTNode *valor)
    : ASTNode(NodeType::NAMED_ARGUMENT), nome(nome), valor(valor)
{
}

//======================================
// ImportNode
//======================================

ImportNode::ImportNode(
    const std::string& pacote,
    const std::string& apelido)
    : ASTNode(NodeType::IMPORT)
{
    this->pacote = pacote;
    this->apelido = apelido;
}
//======================================
// ReturnNode
//======================================

ReturnNode::ReturnNode(
    ASTNode* valor
)
    : ASTNode(NodeType::RETURN),
      valor(valor)
{
}

//======================================
// BlockNode
//======================================

BlockNode::BlockNode(
    const std::vector<ASTNode*>& comandos
)
    : ASTNode(NodeType::BLOCK),
      comandos(comandos)
{
}

//======================================
// IfNode
//======================================

IfNode::IfNode(
    ASTNode* condicao,
    ASTNode* verdadeiro,
    ASTNode* falso
)
    : ASTNode(NodeType::IF),
      condicao(condicao),
      verdadeiro(verdadeiro),
      falso(falso)
{
}

//======================================
// WhileNode
//======================================

WhileNode::WhileNode(
    ASTNode* condicao,
    ASTNode* corpo
)
    : ASTNode(NodeType::WHILE),
      condicao(condicao),
      corpo(corpo)
{
}

//======================================
// ForNode
//======================================

ForNode::ForNode(
    ASTNode* inicializador,
    ASTNode* condicao,
    ASTNode* incremento,
    ASTNode* corpo
)
    : ASTNode(NodeType::FOR),
      inicializador(inicializador),
      condicao(condicao),
      incremento(incremento),
      corpo(corpo)
{
}

//======================================
// FunctionNode
//======================================

FunctionNode::FunctionNode(
    const std::string& nome,
    const std::vector<std::string>& parametros,
    ASTNode* corpo,
    const std::vector<ASTNode *>& valoresPadrao
)
    : ASTNode(NodeType::FUNCTION),
      nome(nome),
      parametros(parametros),
      valoresPadrao(valoresPadrao),
      corpo(corpo)
{
}

ListNode::ListNode(
    const std::vector<ASTNode*>& elementos
)
    : ASTNode(NodeType::LIST),
      elementos(elementos)
{
}

MemberNode::MemberNode(
    ASTNode* objeto,
    const std::string& nome
)
    : ASTNode(NodeType::MEMBER),
      objeto(objeto),
      nome(nome)
{
}

IndexNode::IndexNode(
    ASTNode* objeto,
    ASTNode* indice
)
    : ASTNode(NodeType::INDEX),
      objeto(objeto),
      indice(indice)
{
}

MethodCallNode::MethodCallNode(
    ASTNode *objeto,
    const std::string &metodo,
    const std::vector<ASTNode *> &argumentos,
    const std::vector<NamedArgumentNode *> &argumentosNomeados)
    : ASTNode(NodeType::METHOD_CALL),
      objeto(objeto),
      metodo(metodo),
      argumentos(argumentos),
      argumentosNomeados(argumentosNomeados)
{
}

ImportListNode::ImportListNode(const std::vector<ImportNode*>& imports)
    : ASTNode(NodeType::IMPORT_LIST), imports(imports)
{
}

AliasListNode::AliasListNode(const std::vector<std::pair<std::string, std::string>>& apelidos)
    : ASTNode(NodeType::ALIAS_LIST), apelidos(apelidos)
{
}

InfoNode::InfoNode(const std::vector<std::pair<std::string, ASTNode*>>& propriedades)
    : ASTNode(NodeType::INFO), propriedades(propriedades)
{
}

LibraryNode::LibraryNode(const std::string& nome, const std::string& baseUrl,
    const std::vector<std::pair<std::string, ASTNode*>>& headers,
    const std::vector<FunctionNode*>& funcoes, bool api)
    : ASTNode(api ? NodeType::API_LIBRARY : NodeType::LIBRARY), nome(nome),
      baseUrl(baseUrl), headers(headers), funcoes(funcoes), api(api)
{
}

FunctionExpressionNode::FunctionExpressionNode(
    const std::vector<std::string>& parametros,
    ASTNode* corpo,
    const std::vector<ASTNode *>& valoresPadrao)
    : ASTNode(NodeType::FUNCTION_EXPRESSION), parametros(parametros), valoresPadrao(valoresPadrao), corpo(corpo)
{
}
