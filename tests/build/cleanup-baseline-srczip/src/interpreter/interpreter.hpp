#ifndef INTERPRETER_HPP
#define INTERPRETER_HPP

#include <set>
#include <string>
#include <vector>
#include <unordered_map>

#include "../parser/ast.hpp"
#include "../runtime/scope.hpp"
#include "../runtime/value.hpp"
#include "../runtime/builtin.hpp"
#include "../runtime/call_arguments.hpp"
#include "../modules/module_resolver.hpp"
#include "control.hpp"
#include "../std/time/time_runtime.hpp"

class Interpreter
{
private:
    Scope global;
    Scope *escopoAtual;

    std::set<std::string> bibliotecas;
    ModuleResolver moduleResolver;
    std::unordered_map<std::string, std::string> metadadosAtuais;
    // Mantém NativeObjects de servidor vivos após o último statement do
    // script. Sem esta referência, o Scope libera app e o destrutor fecha o
    // socket imediatamente.
    std::vector<std::shared_ptr<class HttpServer>> servidoresAtivos;
    TimeRuntime tempoRuntime;

    std::string valorParaTexto(Value valor);

    Value visitar(ASTNode *node);

    // Literais
    Value visitarNumber(NumberNode *node);
    Value visitarDuration(DurationNode *node);
    Value visitarString(StringNode *node);
    Value visitarBoolean(BooleanNode *node);
    Value visitarList(ListNode *node);
    Value visitarObject(ObjectNode *node);
    Value visitarNull(NullNode *node);
    Value visitarIndex(
        IndexNode *node);
    Value visitarMethodCall(
        MethodCallNode *node);
    Value visitarMember(MemberNode *node);

    // Variáveis
    Value visitarIdentifier(IdentifierNode *node);
    Value visitarVariable(VariableNode *node);

    // Expressões
    Value visitarBinary(BinaryNode *node);
    Value visitarUnary(UnaryNode *node);

    // Estruturas
    Value visitarBlock(BlockNode *node);
    Value visitarIf(IfNode *node);
    Value visitarWhile(WhileNode *node);
    Value visitarFor(ForNode *node);
    Value visitarSwitch(SwitchNode *node);
    Value visitarReturn(ReturnNode *node);
    Value visitarBreak(BreakNode *node);

    Value visitarContinue(ContinueNode *node);

    // Funções
    Value visitarFunction(FunctionNode *node);
    Value visitarFunctionExpression(FunctionExpressionNode *node);
    Value visitarCall(CallNode *node);
    Value visitarImport(
        ImportNode *node);
    Value visitarImportList(ImportListNode *node);
    Value visitarAliases(AliasListNode *node);
    Value visitarInfo(InfoNode *node);
    Value visitarLibrary(LibraryNode *node);
    CallArguments avaliarArgumentos(
        const std::vector<ASTNode *> &posicionais,
        const std::vector<NamedArgumentNode *> &nomeados);
    Value executarFunctionValue(Function *funcao, const CallArguments &argumentos);
    Value executarFunctionValue(Function *funcao, const std::vector<Value> &argumentos);

public:
    Interpreter();

    void executar(
        std::vector<ASTNode *> arvore);
    void registrarServidor(const std::shared_ptr<class HttpServer> &servidor);
    bool temServidoresAtivos() const;
    void aguardarServidores();
    bool temTimersAtivos() const;
    void aguardarTimers();
};

#endif
