#include "runtime/core/byte_buffer.hpp"
#include "runtime/core/value.hpp"
#include "runtime/core/function_spec.hpp"
#include "diagnostics/runtime_error.hpp"
#include <openssl/evp.h>
#include <limits>
#include <utility>

namespace
{
bool validUtf8(const std::vector<std::uint8_t>& data)
{
    for (std::size_t i = 0; i < data.size();)
    {
        const auto first = data[i++];
        if (first < 0x80) continue;
        unsigned remaining;
        std::uint32_t code;
        std::uint32_t minimum;
        if (first >= 0xc2 && first <= 0xdf) { remaining = 1; code = first & 0x1f; minimum = 0x80; }
        else if (first >= 0xe0 && first <= 0xef) { remaining = 2; code = first & 0x0f; minimum = 0x800; }
        else if (first >= 0xf0 && first <= 0xf4) { remaining = 3; code = first & 0x07; minimum = 0x10000; }
        else return false;
        if (data.size() - i < remaining) return false;
        while (remaining--)
        {
            const auto next = data[i++];
            if ((next & 0xc0) != 0x80) return false;
            code = (code << 6) | (next & 0x3f);
        }
        if (code < minimum || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff)) return false;
    }
    return true;
}
}

ByteBuffer::ByteBuffer(std::vector<std::uint8_t> data)
    : NativeObject("bytes"), storage(std::move(data)) {}

std::string ByteBuffer::representar() const { return "[Bytes: " + std::to_string(storage.size()) + "]"; }

std::string ByteBuffer::paraJson() const
{
    throw JLRuntimeError(JLErrorCode::TYPE, "BYTES nao pode ser serializado implicitamente como JSON.",
        "json.stringify", "value", "JSON value", "BYTES", {}, "Use toHex(), toBase64() ou toString(encoding).");
}

bool ByteBuffer::possuiPropriedade(const std::string& name) const
{
    return name == "size" || name == "tamanho" || name == "length" || name == "comprimento";
}

Value ByteBuffer::obterPropriedade(const std::string& name) const
{
    if (possuiPropriedade(name)) return Value::fromNumber(static_cast<double>(storage.size()));
    throw JLRuntimeError(JLErrorCode::ARGUMENT, "Propriedade BYTES desconhecida: " + name, "bytes." + name);
}

bool ByteBuffer::possuiMetodo(const std::string& name) const
{
    return name == "toString" || name == "paraTexto" || name == "toHex" || name == "paraHex" ||
           name == "toBase64" || name == "paraBase64";
}

Value ByteBuffer::executarMetodo(const std::string& name, const std::vector<Value>& args)
{
    CallArguments call;
    call.positional = args;
    return executarMetodoNomeado(name, call);
}

Value ByteBuffer::executarMetodoNomeado(const std::string& name, const CallArguments& args)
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
            ? [&] { for (auto byte : storage) if (byte > 0x7f) return false; return true; }()
            : validUtf8(storage);
        if (!valid)
            throw JLRuntimeError(JLErrorCode::TYPE, "Bytes invalidos para a codificacao solicitada.",
                spec.name, "encoding", bound[0].texto, "BYTES", {}, "Use a codificacao correta; nenhum byte foi substituido.");
        return Value::fromString(std::string(storage.begin(), storage.end()));
    }
    if (name == "toHex" || name == "paraHex")
    {
        if (storage.size() > std::string().max_size() / 2)
            throw JLRuntimeError(JLErrorCode::ARGUMENT, "Buffer muito grande para hexadecimal.", spec.name);
        const char* digits = "0123456789abcdef";
        std::string output(storage.size() * 2, '\0');
        for (std::size_t i = 0; i < storage.size(); ++i)
        {
            output[2 * i] = digits[storage[i] >> 4];
            output[2 * i + 1] = digits[storage[i] & 15];
        }
        return Value::fromString(output);
    }
    if (storage.empty()) return Value::fromString("");
    // EVP lengths and return value are int, including the encoded size.
    if (storage.size() > static_cast<std::size_t>(std::numeric_limits<int>::max() / 4) * 3 - 2)
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "Buffer muito grande para Base64.", spec.name);
    std::string output(4 * ((storage.size() + 2) / 3) + 1, '\0');
    const int size = EVP_EncodeBlock(reinterpret_cast<unsigned char*>(output.data()),
        storage.data(), static_cast<int>(storage.size()));
    if (size < 0) throw JLRuntimeError(JLErrorCode::INTERNAL, "Falha ao codificar Base64.", spec.name);
    output.resize(static_cast<std::size_t>(size));
    return Value::fromString(output);
}
