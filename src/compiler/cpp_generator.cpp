#include "compiler/cpp_generator.hpp"
#include "runtime/time/duration.hpp"

#include <stdexcept>
#include <sstream>
#include <algorithm>
#include <iomanip>
#include <limits>

std::string CppGenerator::gerar(const std::vector < ASTNode * > & arvore) {
    funcoes.clear();
    for (ASTNode * node: arvore)
    if (node->tipo == NodeType::FUNCTION)
    funcoes[static_cast < FunctionNode * >(node)->nome] = static_cast < FunctionNode * >(node);
    std::ostringstream saida;
    saida << "#include <chrono>\n#include <iostream>\n#include <stdexcept>\n#include <string>\n#include <thread>\n#include <type_traits>\n\n";
    saida << "inline void jls_wait(std::chrono::milliseconds d) { if (d.count() < 0) throw std::runtime_error(\"duracao negativa\"); std::this_thread::sleep_for(d); }\n";
    saida << "template <typename T> void jls_wait(T ms) { if (ms < 0) throw std::runtime_error(\"duracao negativa\"); std::this_thread::sleep_for(std::chrono::milliseconds(static_cast<long long>(ms))); }\n\n";
    saida << "inline std::ostream& operator<<(std::ostream& out, std::chrono::milliseconds d) { return out << d.count() << \" ms\"; }\n\n";

    // Funcoes precisam aparecer antes da funcao principal em C++.
    for (ASTNode * node: arvore)
    if (node->tipo == NodeType::FUNCTION)
    saida << comando(node, false) << "\n\n";

    saida << "int main() {\n";
    for (ASTNode * node: arvore)
    if (node->tipo != NodeType::FUNCTION)
    saida << comando(node) << "\n";
    saida << "    return 0;\n}\n";
    return saida.str();
}

std::string CppGenerator::expressao(ASTNode * node) {
    if(node->tipo==NodeType::PIPELINE || node->tipo==NodeType::EXTRACT)
        throw std::runtime_error("Native Core + Flow V1 exige jls run; este backend C++ ainda não implementa pipeline/extração.");
    switch (node->tipo) {
        case NodeType::NUMBER: {
            std::ostringstream literal;
            literal << std::setprecision(std::numeric_limits < double >::max_digits10)
            << static_cast < NumberNode * >(node)->valor;
            auto text = literal.str();
            // Preserve both the double value and its C++ type. std::to_string
            // rounded small values to zero and kept only six fractional digits.
            if (text.find_first_of(".eE") == std::string::npos)
            text += ".0";
            return text;
        }
        case NodeType::DURATION: {
            auto * duracao = static_cast < DurationNode * >(node);
            const auto multiplicador = Duration::converterParaMilissegundos(1, duracao->unidade);
            return "std::chrono::milliseconds(static_cast<long long>((" + expressao(duracao->quantidade) + ") * " +
            std::to_string(multiplicador) + "))";
        }
        case NodeType::STRING: {
            const auto & text = static_cast < StringNode * >(node)->valor;
            return "std::string(\"" + escapar(text) + "\", " + std::to_string(text.size()) + ")";
        }
        case NodeType::COLOR: {
            const auto & text = static_cast < ColorNode * >(node)->valor;
            return "std::string(\"" + escapar(text) + "\", " + std::to_string(text.size()) + ")";
        }
        case NodeType::BOOLEAN:
        return static_cast < BooleanNode * >(node)->valor?"true": "false";
        case NodeType::NULL_NODE:
        return "nullptr";
        case NodeType::IDENTIFIER:
        return static_cast < IdentifierNode * >(node)->nome;
        case NodeType::BINARY: {
            auto * binario = static_cast < BinaryNode * >(node);
            if (binario->operador == "<<<" || binario->operador == ">>>")
                throw std::runtime_error("Compilador C++: deslocamento de 32 bits exige jls run.");
            return "(" + expressao(binario->esquerda) + " " + binario->operador + " " + expressao(binario->direita) + ")";
        }
        case NodeType::UNARY: {
            auto * unario = static_cast < UnaryNode * >(node);
            return "(" + unario->operador + expressao(unario->expressao) + ")";
        }
        case NodeType::CALL: {
            auto * chamada = static_cast < CallNode * >(node);
            if ((chamada->nome == "esperar" || chamada->nome == "wait") &&!funcoes.count(chamada->nome)) {
                if (!chamada->argumentosNomeados.empty())
                throw std::runtime_error("ArgumentError: esperar()/wait() não declara argumentos nomeados.");
                if (chamada->argumentos.size() != 1)
                throw std::runtime_error("Compilador: esperar()/wait() espera uma duração.");
                return "jls_wait(" + expressao(chamada->argumentos[0]) + ")";
            }
            return chamada->nome + "(" + argumentos(chamada) + ")";
        }
        case NodeType::AWAIT:
        case NodeType::THROW:
        throw std::runtime_error("Compilador C++: async/throw exige jls run.");
        case NodeType::FUNCTION_EXPRESSION: {
            auto * funcao = static_cast < FunctionExpressionNode * >(node);
            if (funcao->asynchronous)
            throw std::runtime_error("Compilador C++: async exige jls run.");
            std::string params;
            for (size_t i = 0; i < funcao->parametros.size(); ++i) {
                if (i)
                params += ", ";
                params += "auto " + funcao->parametros[i];
                if (i < funcao->valoresPadrao.size() && funcao->valoresPadrao[i])
                throw std::runtime_error("Compilador: parâmetros padrão em funções anônimas ainda não são suportados pelo backend C++.");
            }
            return "[=](" + params + ") mutable " + bloco(static_cast < BlockNode * >(funcao->corpo));
        }
        default:
        throw std::runtime_error("Compilador: expressao ainda nao suportada neste backend.");
    }
}

std::string CppGenerator::comando(ASTNode * node, bool adicionarPontoVirgula) {
    const std::string fim = adicionarPontoVirgula?";": "";
    switch (node->tipo) {
        case NodeType::PIPELINE:
        case NodeType::EXTRACT:
            return expressao(node); // Uses the same explicit unsupported diagnostic.
        case NodeType::VARIABLE: {
            auto * variavel = static_cast < VariableNode * >(node);
            return indentacao() + "auto " + variavel->nome + " = " + expressao(variavel->valor) + fim;
        }
        case NodeType::CALL: {
            auto * chamada = static_cast < CallNode * >(node);
            if ((chamada->nome == "mostrar" || chamada->nome == "show") &&!funcoes.count(chamada->nome)) {
                if (!chamada->argumentosNomeados.empty())
                throw std::runtime_error("ArgumentError: mostrar()/show() não declara argumentos nomeados.");
                if (chamada->argumentos.size() != 1)
                throw std::runtime_error("Compilador: mostrar() espera um argumento.");
                return indentacao() + "std::cout << " + expressao(chamada->argumentos[0]) + " << '\\n'" + fim;
            }
            return indentacao() + expressao(node) + fim;
        }
        case NodeType::RETURN: {
            auto * retorno = static_cast < ReturnNode * >(node);
            return indentacao() + "return " +(retorno->valor?expressao(retorno->valor): "0") + fim;
        }
        case NodeType::BLOCK:
        return bloco(static_cast < BlockNode * >(node));
        case NodeType::IF: {
            auto * se = static_cast < IfNode * >(node);
            std::string resultado = indentacao() + "if " + expressao(se->condicao) + " " + bloco(static_cast < BlockNode * >(se->verdadeiro));
            if (se->falso)
            resultado += " else " + bloco(static_cast < BlockNode * >(se->falso));
            return resultado;
        }
        case NodeType::WHILE: {
            auto * enquanto = static_cast < WhileNode * >(node);
            return indentacao() + "while " + expressao(enquanto->condicao) + " " + bloco(static_cast < BlockNode * >(enquanto->corpo));
        }
        case NodeType::FOR: {
            auto * para = static_cast < ForNode * >(node);
            std::string inicio = comando(para->inicializador, false);
            if (inicio.rfind(indentacao(), 0) == 0)
            inicio.erase(0, indentacao().size());
            std::string incremento = expressao(para->incremento);
            return indentacao() + "for (" + inicio + "; " + expressao(para->condicao) + "; " + incremento + ") " + bloco(static_cast < BlockNode * >(para->corpo));
        }
        case NodeType::FUNCTION: {
            auto * funcao = static_cast < FunctionNode * >(node);
            if (funcao->asynchronous) throw std::runtime_error("Compilador C++: async exige jls run.");
            std::string params;
            for (size_t i = 0; i < funcao->parametros.size(); ++i) {
                if (i)
                params += ", ";
                params += "auto " + funcao->parametros[i];
                if (i < funcao->valoresPadrao.size() && funcao->valoresPadrao[i])
                params += " = " + expressao(funcao->valoresPadrao[i]);
            }
            return "auto " + funcao->nome + "(" + params + ") " + bloco(static_cast < BlockNode * >(funcao->corpo));
        }
        case NodeType::IMPORT:
        case NodeType::IMPORT_LIST:
        throw std::runtime_error(
            "Compilador nativo: módulos oficiais ainda dependem do runtime JLScript. "
            "Use 'jls run' ou 'jls compile'; o build não gerará um executável incompleto.");
        default:
        throw std::runtime_error("Compilador: comando ainda nao suportado neste backend.");
    }
}

std::string CppGenerator::bloco(BlockNode * node) {
    std::string resultado = "{\n";
    ++nivel;
    for (ASTNode * comandoDoBloco: node->comandos)
    resultado += comando(comandoDoBloco) + "\n";
    --nivel;
    return resultado + indentacao() + "}";
}

std::string CppGenerator::indentacao() const {
    return std::string(static_cast < size_t >(nivel) * 4, ' ');
}

std::string CppGenerator::escapar(const std::string & texto) const {
    std::string resultado;
    for (char c: texto) {
        const auto byte = static_cast < unsigned char >(c);
        if (c == '\\' || c == '"') {
            resultado += '\\';
            resultado += c;
        }
        else if (byte < 0x20 || byte >= 0x7f) {
            // Fixed-width octal keeps UTF-8 bytes and NUL portable and cannot
            // accidentally absorb a following hexadecimal digit.
            resultado += '\\';
            resultado += static_cast < char >('0' +((byte >> 6) & 7));
            resultado += static_cast < char >('0' +((byte >> 3) & 7));
            resultado += static_cast < char >('0' +(byte & 7));
        }
        else
        resultado += c;
    }
    return resultado;
}

std::string CppGenerator::argumentos(const std::vector < ASTNode * > & lista) {
    std::string resultado;
    for (size_t i = 0; i < lista.size(); ++i) {
        if (i)
        resultado += ", ";
        resultado += expressao(lista[i]);
    }
    return resultado;
}

std::string CppGenerator::argumentos(const CallNode * chamada) {
    const auto declaracao = funcoes.find(chamada->nome);
    if (declaracao == funcoes.end()) {
        if (chamada->argumentosNomeados.empty())
        return argumentos(chamada->argumentos);
        throw std::runtime_error("Compilador: não é possível resolver argumentos nomeados da função '" + chamada->nome + "'.");
    }
    FunctionNode * funcao = declaracao->second;
    if (chamada->argumentos.size() > funcao->parametros.size())
    throw std::runtime_error("ArgumentError: argumentos posicionais demais em '" + chamada->nome + "'.");
    std::vector < ASTNode * > valores(funcao->parametros.size(), nullptr);
    for (size_t i = 0; i < chamada->argumentos.size(); ++i)
    valores[i] = chamada->argumentos[i];
    for (NamedArgumentNode * nomeado: chamada->argumentosNomeados) {
        const auto parametro = std::find(funcao->parametros.begin(), funcao->parametros.end(),
            nomeado->nome);
        if (parametro == funcao->parametros.end())
        throw std::runtime_error("ArgumentError: o argumento '" + nomeado->nome + "' não existe em '" + chamada->nome + "'.");
        const size_t indice = static_cast < size_t >(std::distance(funcao->parametros.begin(),
            parametro));
        if (valores[indice])
        throw std::runtime_error("ArgumentError: o argumento '" + nomeado->nome + "' foi informado duas vezes.");
        valores[indice] = nomeado->valor;
    }
    for (size_t i = 0; i < valores.size(); ++i) {
        if (!valores[i] && i < funcao->valoresPadrao.size())
        valores[i] = funcao->valoresPadrao[i];
        if (!valores[i])
        throw std::runtime_error("ArgumentError: o argumento obrigatório '" + funcao->parametros[i] + "' não foi informado.");
    }
    return argumentos(valores);
}
