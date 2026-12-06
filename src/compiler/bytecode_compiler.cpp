#include "compiler/bytecode_compiler.hpp"
#include "runtime/modules/library_manifest.hpp"

#include "frontend/lexer/lexer.hpp"
#include "frontend/parser/parser.hpp"

#include <filesystem>
#include <fstream>
#include <array>
#include <cstdint>
#include <sstream>
#include <iomanip>
#include <stdexcept>
#include <algorithm>

#include <openssl/sha.h>

namespace fs = std::filesystem;

namespace {
    void emitirExpressao(ASTNode * node, std::ostream & saida);

    void emitirArgumentos(const std::vector < ASTNode * > & posicionais,
        const std::vector < NamedArgumentNode * > & nomeados,
        std::ostream & saida) {
        for (ASTNode * argumento: posicionais) {
            saida << "POSITIONAL_ARGUMENT\n";
            emitirExpressao(argumento, saida);
        }
        for (NamedArgumentNode * argumento: nomeados) {
            saida << "NAMED_ARGUMENT " << argumento->nome << "\n";
            emitirExpressao(argumento->valor, saida);
        }
    }

    void emitir(ASTNode * node, std::ostream & saida) {
        if(node->tipo==NodeType::PIPELINE || node->tipo==NodeType::EXTRACT)
            throw std::runtime_error("Native Core + Flow V1 exige o interpretador. Use jls run; o backend .jlb ainda não executa pipeline/extração.");
        switch (node->tipo) {
            case NodeType::VARIABLE: {
                auto * n = static_cast < VariableNode * >(node);
                saida << "DECLARE " << n->nome << "\n";
                emitirExpressao(n->valor, saida);
                break;
            }
            case NodeType::CALL: {
                auto * n = static_cast < CallNode * >(node);
                saida << "CALL " << n->nome << " " << n->argumentos.size()
                << " " << n->argumentosNomeados.size() << "\n";
                emitirArgumentos(n->argumentos, n->argumentosNomeados, saida);
                saida << "END_CALL\n";
                break;
            }
            case NodeType::METHOD_CALL:
            emitirExpressao(node, saida);
            break;
            case NodeType::FUNCTION: {
                auto * n = static_cast < FunctionNode * >(node);
                if (n->asynchronous) throw std::runtime_error("Bytecode: async exige o interpretador; use jls run.");
                saida << "FUNCTION " << n->nome << " " << n->parametros.size() << "\n";
                for (size_t i = 0; i < n->parametros.size(); ++i) {
                    saida << "PARAMETER " << n->parametros[i] << " "
                    <<((i < n->valoresPadrao.size() && n->valoresPadrao[i])?"DEFAULT": "REQUIRED") << "\n";
                    if (i < n->valoresPadrao.size() && n->valoresPadrao[i])
                    emitirExpressao(n->valoresPadrao[i], saida);
                }
                emitir(n->corpo, saida);
                saida << "END_FUNCTION\n";
                break;
            }
            case NodeType::BLOCK:
            for (ASTNode * filho: static_cast < BlockNode * >(node)->comandos)
            emitir(filho, saida);
            break;
            case NodeType::IF:
            saida << "IF\n";
            break;
            case NodeType::WHILE:
            saida << "WHILE\n";
            break;
            case NodeType::FOR:
            saida << "FOR\n";
            break;
            case NodeType::RETURN:
            saida << "RETURN\n";
            break;
            case NodeType::IMPORT: {
                auto * n = static_cast < ImportNode * >(node);
                saida << "IMPORT " << n->pacote;
                if (!n->apelido.empty())
                saida << " AS " << n->apelido;
                saida << "\n";
                break;
            }
            case NodeType::IMPORT_LIST: {
                auto * n = static_cast < ImportListNode * >(node);
                saida << "IMPORT_LIST " << n->imports.size() << "\n";
                for (ImportNode * item: n->imports)
                emitir(item, saida);
                saida << "END_IMPORT_LIST\n";
                break;
            }
            case NodeType::AWAIT:
            case NodeType::THROW:
            case NodeType::TRY:
            throw std::runtime_error("Bytecode: try/catch/finally ainda nao e executavel pelo backend .jlb; use jls run.");
            default:
            saida << "NODE " << static_cast < int >(node->tipo) << "\n";
            break;
        }
    }

    void emitirExpressao(ASTNode * node, std::ostream & saida) {
        if (!node)
        return;
        if(node->tipo==NodeType::PIPELINE || node->tipo==NodeType::EXTRACT)
            throw std::runtime_error("Native Core + Flow V1 exige jls run; pipeline/extração não são emitidos como instruções fictícias.");
        if (node->tipo == NodeType::AWAIT || node->tipo == NodeType::THROW ||(node->tipo == NodeType::FUNCTION_EXPRESSION && static_cast < FunctionExpressionNode * >(node)->asynchronous)) throw std::runtime_error("Bytecode: async/throw exige jls run.");
        if (node->tipo == NodeType::STYLE_SHEET) {
            const auto * sheet = static_cast < StyleSheetNode * >(node);
            saida << "STYLE_SHEET " << sheet->rules.size() << "\n";
            for (const auto & rule: sheet->rules) {
                saida << "STYLE_SELECTOR " << static_cast < int >(rule.kind) << " " << rule.name << "\n";
                emitirExpressao(rule.declarations, saida);
            }
            saida << "END_STYLE_SHEET\n";
            return;
        }
        if (node->tipo == NodeType::UI_ELEMENT) {
            auto * element = static_cast < UIElementNode * >(node);
            saida << "UI_ELEMENT " << element->elementType << " " << element->children.size() << "\n";
            for (const auto & attribute: element->attributes) {
                saida << "UI_ATTRIBUTE " << attribute.name << "\n";
                emitirExpressao(attribute.value, saida);
            }
            if (element->value)
            emitirExpressao(element->value, saida);
            for (UIElementNode * child: element->children)
            emitirExpressao(child, saida);
            saida << "END_UI_ELEMENT\n";
            return;
        }
        if (node->tipo == NodeType::STRING) {
            saida << "STRING " << std::quoted(static_cast < StringNode * >(node)->valor) << "\n";
            return;
        }
        if (node->tipo == NodeType::STYLE_LENGTH) {
            auto * length = static_cast < StyleLengthNode * >(node);
            saida << "STYLE_LENGTH " << length->unidade << "\n";
            emitirExpressao(length->quantidade, saida);
            return;
        }
        if (node->tipo == NodeType::OBJECT) {
            auto * object = static_cast < ObjectNode * >(node);
            saida << "OBJECT " << object->propriedades.size() << "\n";
            for (const auto & entry: object->propriedades) {
                saida << "PROPERTY " << entry.first << "\n";
                emitirExpressao(entry.second, saida);
            }
            saida << "END_OBJECT\n";
            return;
        }
        if (node->tipo == NodeType::CALL) {
            auto * n = static_cast < CallNode * >(node);
            saida << "CALL_EXPRESSION " << n->nome << " " << n->argumentos.size()
            << " " << n->argumentosNomeados.size() << "\n";
            emitirArgumentos(n->argumentos, n->argumentosNomeados, saida);
            saida << "END_CALL_EXPRESSION\n";
            return;
        }
        if (node->tipo == NodeType::METHOD_CALL) {
            auto * n = static_cast < MethodCallNode * >(node);
            saida << "METHOD_CALL_EXPRESSION " << n->metodo << " " << n->argumentos.size()
            << " " << n->argumentosNomeados.size() << "\n";
            saida << "RECEIVER\n";
            emitirExpressao(n->objeto, saida);
            emitirArgumentos(n->argumentos, n->argumentosNomeados, saida);
            saida << "END_METHOD_CALL_EXPRESSION\n";
            return;
        }
        if (node->tipo == NodeType::FUNCTION_EXPRESSION) {
            auto * n = static_cast < FunctionExpressionNode * >(node);
            saida << "ANONYMOUS_FUNCTION " << n->parametros.size() << "\n";
            for (size_t i = 0; i < n->parametros.size(); ++i) {
                const bool padrao = i < n->valoresPadrao.size() && n->valoresPadrao[i];
                saida << "PARAMETER " << n->parametros[i] << " " <<(padrao?"DEFAULT": "REQUIRED") << "\n";
                if (padrao)
                emitirExpressao(n->valoresPadrao[i], saida);
            }
            emitir(n->corpo, saida);
            saida << "END_ANONYMOUS_FUNCTION\n";
            return;
        }
        saida << "EXPRESSION " << static_cast < int >(node->tipo) << "\n";
    }

    constexpr std::uint16_t versaoBytecode = 1;
    constexpr std::uint64_t tamanhoMaximoPayload = 64ULL * 1024ULL * 1024ULL;

    template < typename T >
    void escreverLe(std::ostream & saida, T valor) {
        for (size_t i = 0; i < sizeof(T); ++i)
        saida.put(static_cast < char >((valor >>(i * 8)) & 0xFF));
    }

    template < typename T >
    T lerLe(std::istream & entrada) {
        T valor = 0;
        for (size_t i = 0; i < sizeof(T); ++i) {
            const int byte = entrada.get();
            if (byte == EOF)
            throw std::runtime_error("JL006: bytecode truncado no cabecalho.");
            valor |= static_cast < T >(static_cast < unsigned char >(byte)) <<(i * 8);
        }
        return valor;
    }
}

void BytecodeCompiler::compilarArquivo(const std::string & arquivoFonte,
    const std::string & arquivoSaida) {
    const fs::path fonte(arquivoFonte);
    if (!fs::exists(fonte))
    throw std::runtime_error("Arquivo nao encontrado: " + arquivoFonte);
    std::ifstream entrada(fonte, std::ios::binary);
    std::string codigo((std::istreambuf_iterator < char >(entrada)),
        std::istreambuf_iterator < char >());
    Lexer lexer(codigo);
    auto tokens = lexer.analisar();
    const bool usesFlow = std::any_of(tokens.begin(), tokens.end(), [](const Token &token) {
        return token.tipo == TokenType::PIPELINE || token.tipo == TokenType::EXTRACT;
    });
    Parser parser(std::move(tokens));
    const auto arvore = parser.analisar();
    // The current structural emitter skips unsupported statement bodies. Check
    // typed tokens too, so Flow in a function/branch cannot silently become NODE.
    if (usesFlow)
        throw std::runtime_error("Native Core + Flow V1 exige jls run; o backend .jlb ainda nao executa pipeline/extracao, inclusive dentro de funcoes.");

    const fs::path destino = arquivoSaida.empty()?fonte.parent_path() / "build" /(fonte.stem().string() + ".jlb"): fs::path(arquivoSaida);
    fs::create_directories(destino.parent_path());
    if (fs::exists(destino)) {
        std::ifstream previous(destino, std::ios::binary);
        char magic[4]{};
        previous.read(magic, sizeof(magic));
        if (previous.gcount() != 4 || std::string(magic, 4) != "JLSB")
            throw std::runtime_error("JL006: o destino existe e nao e bytecode JLSB: " + destino.u8string());
    }
    std::ostringstream payload;
    for (const auto &binding : jls::libraries::bindingsFor(fs::weakly_canonical(fonte), arvore)) {
        ImportNode import("#" + binding.module, binding.alias);
        emitir(&import, payload);
    }
    for (ASTNode * node: arvore)
    emitir(node, payload);
    const std::string conteudo = payload.str();
    if (conteudo.size() > tamanhoMaximoPayload)
    throw std::runtime_error("JL006: bytecode excede o limite seguro de 64 MiB.");

    std::array < unsigned char,
    SHA256_DIGEST_LENGTH > digest {
};
SHA256(reinterpret_cast < const unsigned char * >(conteudo.data()), conteudo.size(), digest.data());

std::ofstream saida(destino, std::ios::binary | std::ios::trunc);
if (!saida)
throw std::runtime_error("Nao foi possivel criar o bytecode.");
saida.write("JLSB", 4);
escreverLe < std::uint16_t >(saida, versaoBytecode);
escreverLe < std::uint16_t >(saida, 0);
// flags reservadas
escreverLe < std::uint64_t >(saida, static_cast < std::uint64_t >(conteudo.size()));
saida.write(reinterpret_cast < const char * >(digest.data()), digest.size());
saida.write(conteudo.data(), static_cast < std::streamsize >(conteudo.size()));
saida.close();
validarArquivo(destino.string());
}

void BytecodeCompiler::validarArquivo(const std::string & arquivo) {
    const fs::path caminho(arquivo);
    std::error_code ec;
    const std::uintmax_t tamanhoArquivo = fs::file_size(caminho, ec);
    constexpr std::uint64_t tamanhoCabecalho = 4 + 2 + 2 + 8 + SHA256_DIGEST_LENGTH;
    if (ec || tamanhoArquivo < tamanhoCabecalho || tamanhoArquivo > tamanhoCabecalho + tamanhoMaximoPayload)
    throw std::runtime_error("JL006: tamanho de bytecode invalido.");

    std::ifstream entrada(caminho, std::ios::binary);
    char magic[4] {
};
entrada.read(magic, sizeof(magic));
if (entrada.gcount() != 4 || std::string(magic, 4) != "JLSB")
throw std::runtime_error("JL006: magic header JLSB ausente.");
const auto versao = lerLe < std::uint16_t >(entrada);
const auto flags = lerLe < std::uint16_t >(entrada);
const auto tamanho = lerLe < std::uint64_t >(entrada);
if (versao != versaoBytecode)
throw std::runtime_error("JL006: versao de bytecode nao suportada.");
if (flags != 0)
throw std::runtime_error("JL006: flags de bytecode desconhecidas.");
if (tamanho > tamanhoMaximoPayload || tamanhoArquivo != tamanhoCabecalho + tamanho)
throw std::runtime_error("JL006: comprimento declarado do bytecode e invalido.");

std::array < unsigned char,
SHA256_DIGEST_LENGTH > esperado {
};
entrada.read(reinterpret_cast < char * >(esperado.data()), esperado.size());
if (entrada.gcount() != static_cast < std::streamsize >(esperado.size()))
throw std::runtime_error("JL006: bytecode truncado no resumo.");
std::string payload(static_cast < size_t >(tamanho), '\0');
entrada.read(payload.data(), static_cast < std::streamsize >(payload.size()));
if (entrada.gcount() != static_cast < std::streamsize >(payload.size()))
throw std::runtime_error("JL006: bytecode truncado no payload.");
std::array < unsigned char,
SHA256_DIGEST_LENGTH > calculado {
};
SHA256(reinterpret_cast < const unsigned char * >(payload.data()), payload.size(),
    calculado.data());
if (calculado != esperado)
throw std::runtime_error("JL006: integridade SHA-256 do bytecode invalida.");
}
