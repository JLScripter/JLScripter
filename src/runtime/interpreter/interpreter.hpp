#ifndef INTERPRETER_HPP
#define INTERPRETER_HPP

#include <set>
#include <string>
#include <vector>
#include <unordered_map>
#include <functional>
#include <filesystem>
#include <memory>
#include <unordered_set>

#include "frontend/ast/ast.hpp"
#include "runtime/core/scope.hpp"
#include "runtime/core/value.hpp"
#include "runtime/core/builtin.hpp"
#include "runtime/core/call_arguments.hpp"
#include "runtime/modules/module_resolver.hpp"
#include "runtime/modules/module_registry.hpp"
#include "runtime/interpreter/control.hpp"
#include "runtime/time/time_runtime.hpp"

class Interpreter
{
private:
    // Declarado antes do Scope para ser destruido depois dele: funcoes e
    // closures podem referenciar estes nós durante toda a sessao do REPL.
    std::vector<std::unique_ptr<ASTNode>> astNodes;
    std::vector<std::shared_ptr<Scope>> packageScopes;
    // Root modules outlive scopes containing borrowed Module values.
    ModuleRegistry moduleRegistry;
    Scope global;
    Scope *escopoAtual;

    std::set<std::string> bibliotecas;
    ModuleResolver moduleResolver;
    // Mantém NativeObjects de servidor vivos após o último statement do
    // script. Sem esta referência, o Scope libera app e o destrutor fecha o
    // socket imediatamente.
    std::vector<std::shared_ptr<class HttpServer>> servidoresAtivos;
    TimeRuntime tempoRuntime;
    std::vector<std::filesystem::path> sourceStack;
    std::unordered_set<std::string> importedSources;

    std::string valorParaTexto(Value valor);

    Value visitar(ASTNode *node);

    // Literais
    Value visitarNumber(NumberNode *node);
    Value visitarDuration(DurationNode *node);
    Value visitarStyleLength(StyleLengthNode *node);
    Value visitarString(StringNode *node);
    Value visitarBoolean(BooleanNode *node);
    Value visitarList(ListNode *node);
    Value visitarObject(ObjectNode *node);
    Value visitarUIElement(UIElementNode *node);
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
    Value visitarTry(TryNode *node);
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
    Value importarFonte(ImportNode *node);
    std::unique_ptr<Module> carregarPacote(const std::string& name, const std::filesystem::path& entry);
    CallArguments avaliarArgumentos(
        const std::vector<ASTNode *> &posicionais,
        const std::vector<NamedArgumentNode *> &nomeados);
    Value executarFunctionValue(Function *funcao, const CallArguments &argumentos);
    Value executarFunctionValue(Function *funcao, const std::vector<Value> &argumentos);

public:
    Interpreter();
    ~Interpreter();

    Value executar(std::vector<ASTNode *> arvore, const std::string& sourceName = "");
    void adotarNos(std::vector<std::unique_ptr<ASTNode>> nodes);
    void registrarServidor(const std::shared_ptr<class HttpServer> &servidor);
    bool temServidoresAtivos() const;
    void aguardarServidores();
    bool temTimersAtivos() const;
    void aguardarTimers();
    std::function<Value(const std::vector<Value>&)> criarCallbackIsolado(Function *funcao);
};

#endif
