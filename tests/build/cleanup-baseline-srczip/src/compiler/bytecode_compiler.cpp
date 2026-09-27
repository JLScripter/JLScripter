#include "bytecode_compiler.hpp"

#include "../lexer/lexer.hpp"
#include "../parser/parser.hpp"

#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace fs = std::filesystem;

namespace
{
void emitirExpressao(ASTNode* node, std::ofstream& saida);

void emitirArgumentos(const std::vector<ASTNode *> &posicionais,
                      const std::vector<NamedArgumentNode *> &nomeados,
                      std::ofstream &saida)
{
    for (ASTNode *argumento : posicionais)
    {
        saida << "POSITIONAL_ARGUMENT\n";
        emitirExpressao(argumento, saida);
    }
    for (NamedArgumentNode *argumento : nomeados)
    {
        saida << "NAMED_ARGUMENT " << argumento->nome << "\n";
        emitirExpressao(argumento->valor, saida);
    }
}

void emitir(ASTNode* node, std::ofstream& saida)
{
    switch (node->tipo)
    {
    case NodeType::VARIABLE:
    {
        auto* n = static_cast<VariableNode*>(node);
        saida << "DECLARE " << n->nome << "\n";
        emitirExpressao(n->valor, saida);
        break;
    }
    case NodeType::CALL:
    {
        auto* n = static_cast<CallNode*>(node);
        saida << "CALL " << n->nome << " " << n->argumentos.size()
              << " " << n->argumentosNomeados.size() << "\n";
        emitirArgumentos(n->argumentos, n->argumentosNomeados, saida);
        saida << "END_CALL\n";
        break;
    }
    case NodeType::FUNCTION:
    {
        auto* n = static_cast<FunctionNode*>(node);
        saida << "FUNCTION " << n->nome << " " << n->parametros.size() << "\n";
        for (size_t i = 0; i < n->parametros.size(); ++i)
        {
            saida << "PARAMETER " << n->parametros[i] << " "
                  << ((i < n->valoresPadrao.size() && n->valoresPadrao[i]) ? "DEFAULT" : "REQUIRED") << "\n";
            if (i < n->valoresPadrao.size() && n->valoresPadrao[i])
                emitirExpressao(n->valoresPadrao[i], saida);
        }
        emitir(n->corpo, saida);
        saida << "END_FUNCTION\n";
        break;
    }
    case NodeType::BLOCK:
        for (ASTNode* filho : static_cast<BlockNode*>(node)->comandos) emitir(filho, saida);
        break;
    case NodeType::IF: saida << "IF\n"; break;
    case NodeType::WHILE: saida << "WHILE\n"; break;
    case NodeType::FOR: saida << "FOR\n"; break;
    case NodeType::RETURN: saida << "RETURN\n"; break;
    case NodeType::IMPORT: saida << "IMPORT\n"; break;
    case NodeType::IMPORT_LIST: saida << "IMPORT_LIST\n"; break;
    case NodeType::ALIAS_LIST: saida << "ALIAS_LIST\n"; break;
    default: saida << "NODE " << static_cast<int>(node->tipo) << "\n"; break;
    }
}

void emitirExpressao(ASTNode* node, std::ofstream& saida)
{
    if (!node) return;
    if (node->tipo == NodeType::CALL)
    {
        auto *n = static_cast<CallNode *>(node);
        saida << "CALL_EXPRESSION " << n->nome << " " << n->argumentos.size()
              << " " << n->argumentosNomeados.size() << "\n";
        emitirArgumentos(n->argumentos, n->argumentosNomeados, saida);
        saida << "END_CALL_EXPRESSION\n";
        return;
    }
    if (node->tipo == NodeType::METHOD_CALL)
    {
        auto *n = static_cast<MethodCallNode *>(node);
        saida << "METHOD_CALL_EXPRESSION " << n->metodo << " " << n->argumentos.size()
              << " " << n->argumentosNomeados.size() << "\n";
        saida << "RECEIVER\n";
        emitirExpressao(n->objeto, saida);
        emitirArgumentos(n->argumentos, n->argumentosNomeados, saida);
        saida << "END_METHOD_CALL_EXPRESSION\n";
        return;
    }
    if (node->tipo == NodeType::FUNCTION_EXPRESSION)
    {
        auto* n = static_cast<FunctionExpressionNode*>(node);
        saida << "ANONYMOUS_FUNCTION " << n->parametros.size() << "\n";
        for (size_t i = 0; i < n->parametros.size(); ++i)
        {
            const bool padrao = i < n->valoresPadrao.size() && n->valoresPadrao[i];
            saida << "PARAMETER " << n->parametros[i] << " " << (padrao ? "DEFAULT" : "REQUIRED") << "\n";
            if (padrao)
                emitirExpressao(n->valoresPadrao[i], saida);
        }
        emitir(n->corpo, saida);
        saida << "END_ANONYMOUS_FUNCTION\n";
        return;
    }
    saida << "EXPRESSION " << static_cast<int>(node->tipo) << "\n";
}
}

void BytecodeCompiler::compilarArquivo(const std::string& arquivoFonte, const std::string& arquivoSaida)
{
    const fs::path fonte(arquivoFonte);
    if (!fs::exists(fonte)) throw std::runtime_error("Arquivo nao encontrado: " + arquivoFonte);
    std::ifstream entrada(fonte, std::ios::binary);
    std::string codigo((std::istreambuf_iterator<char>(entrada)), std::istreambuf_iterator<char>());
    Lexer lexer(codigo);
    Parser parser(lexer.analisar());
    const auto arvore = parser.analisar();

    const fs::path destino = arquivoSaida.empty() ? fonte.parent_path() / "build" / (fonte.stem().string() + ".jlb") : fs::path(arquivoSaida);
    fs::create_directories(destino.parent_path());
    std::ofstream saida(destino, std::ios::binary);
    if (!saida) throw std::runtime_error("Nao foi possivel criar o bytecode.");
    saida << "JLB 1\n";
    for (ASTNode* node : arvore) emitir(node, saida);
}
