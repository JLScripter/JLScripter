#include "runtime/core/byte_buffer.hpp"
#include "runtime/core/value.hpp"
#include "runtime/core/function_spec.hpp"
#include "diagnostics/runtime_error.hpp"
#include <openssl/evp.h>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <utility>

#include "runtime/text/utf8.hpp"

ByteBuffer::ByteBuffer(std::vector<std::uint8_t> data)
    : NativeObject("bytes"), storage(std::move(data)) {}

std::vector<std::uint8_t> ByteBuffer::decodeBase64(const std::string& text)
{
    if (text.empty()) return {};
    const auto invalid = [] { return std::invalid_argument("Base64 invalido."); };
    if (text.size() % 4 != 0 || text.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        throw invalid();
    const std::size_t padding = text.back() == '=' ? (text[text.size() - 2] == '=' ? 2 : 1) : 0;
    constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const auto count = text.size() - padding;
    for (std::size_t i = 0; i < count; ++i)
        if (alphabet.find(text[i]) == std::string_view::npos) throw invalid();
    if (padding) {
        const auto last = alphabet.find(text[count - 1]);
        const auto unused = padding == 2 ? 15u : 3u;
        if ((last & unused) != 0) throw invalid();
    }
    std::vector<std::uint8_t> decoded(3 * (text.size() / 4));
    const int size = EVP_DecodeBlock(decoded.data(), reinterpret_cast<const unsigned char*>(text.data()), static_cast<int>(text.size()));
    if (size < 0 || static_cast<std::size_t>(size) < padding) throw invalid();
    decoded.resize(static_cast<std::size_t>(size) - padding);
    return decoded;
}

std::string ByteBuffer::representar() const { return "[Bytes: " + std::to_string(storage.size()) + "]"; }

std::string ByteBuffer::paraJson() const
{
    throw JLRuntimeError(JLErrorCode::TYPE, "BYTES nao pode ser serializado implicitamente como JSON.",
                         "json.stringify", "value", "JSON value", "BYTES", {}, "Use toHex(), toBase64() ou toString(encoding).");
}

bool ByteBuffer::possuiPropriedade(const std::string &name) const
{
    return name == "size" || name == "tamanho" || name == "length" || name == "comprimento";
}

Value ByteBuffer::obterPropriedade(const std::string &name) const
{
    if (possuiPropriedade(name))
        return Value::fromNumber(static_cast<double>(storage.size()));
    throw JLRuntimeError(JLErrorCode::ARGUMENT, "Propriedade BYTES desconhecida: " + name, "bytes." + name);
}

bool ByteBuffer::possuiMetodo(const std::string &name) const
{
    return name == "toString" || name == "paraTexto" || name == "toHex" || name == "paraHex" ||
           name == "toBase64" || name == "paraBase64";
}

Value ByteBuffer::executarMetodo(const std::string &name, const std::vector<Value> &args)
{
    CallArguments call;
    call.positional = args;
    return executarMetodoNomeado(name, call);
}

Value ByteBuffer::executarMetodoNomeado(const std::string &name, const CallArguments &args)
{
    if (!possuiMetodo(name))
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "Metodo BYTES desconhecido: " + name, "bytes." + name);
    FunctionSpec spec;
    spec.name = "bytes." + name;
    spec.returns.types = {ValueType::STRING};
    const bool text = name == "toString" || name == "paraTexto";
    if (text)
    {
        ParameterSpec encoding("encoding", {ValueType::STRING});
        encoding.aliases = {"codificacao"};
        encoding.allowedValues = {"utf-8", "utf8", "ascii"};
        spec.parameters = {encoding};
    }
    const auto bound = spec.bind(args);
    if (text)
    {
        const bool valid = bound[0].texto == "ascii"
                               ? [&]
        { for (auto byte : storage) if (byte > 0x7f) return false; return true; }()
                               : jls::utf8::valid(std::string_view(reinterpret_cast<const char*>(storage.data()), storage.size()));
        if (!valid)
            throw JLRuntimeError(JLErrorCode::TYPE, "Bytes invalidos para a codificacao solicitada.",
                                 spec.name, "encoding", bound[0].texto, "BYTES", {}, "Use a codificacao correta; nenhum byte foi substituido.");
        return Value::fromString(std::string(storage.begin(), storage.end()));
    }
    if (name == "toHex" || name == "paraHex")
    {
        if (storage.size() > std::string().max_size() / 2)
            throw JLRuntimeError(JLErrorCode::ARGUMENT, "Buffer muito grande para hexadecimal.", spec.name);
        const char *digits = "0123456789abcdef";
        std::string output(storage.size() * 2, '\0');
        for (std::size_t i = 0; i < storage.size(); ++i)
        {
            output[2 * i] = digits[storage[i] >> 4];
            output[2 * i + 1] = digits[storage[i] & 15];
        }
        return Value::fromString(output);
    }
    if (storage.empty())
        return Value::fromString("");
    // EVP lengths and return value are int, including the encoded size.
    if (storage.size() > static_cast<std::size_t>(std::numeric_limits<int>::max() / 4) * 3 - 2)
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "Buffer muito grande para Base64.", spec.name);
    std::string output(4 * ((storage.size() + 2) / 3) + 1, '\0');
    const int size = EVP_EncodeBlock(reinterpret_cast<unsigned char *>(output.data()),
                                     storage.data(), static_cast<int>(storage.size()));
    if (size < 0)
        throw JLRuntimeError(JLErrorCode::INTERNAL, "Falha ao codificar Base64.", spec.name);
    output.resize(static_cast<std::size_t>(size));
    return Value::fromString(output);
}
