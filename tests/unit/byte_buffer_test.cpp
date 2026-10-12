#include "runtime/core/byte_buffer.hpp"
#include "runtime/core/value.hpp"
#include "diagnostics/runtime_error.hpp"
#include <iostream>
#include <stdexcept>

static void check(bool condition, const char *message)
{
    if (!condition)
        throw std::runtime_error(message);
}

template <typename F>
static void fails(F function, JLErrorCode code)
{
    try
    {
        function();
    }
    catch (const JLRuntimeError &error)
    {
        check(error.code == code, "wrong error category");
        return;
    }
    throw std::runtime_error("invalid bytes accepted");
}

int main()
{
    try
    {
        Value data = Value::fromBytes({0, 255, 128, 65});
        check(data.tipo == ValueType::BYTES && data.verdadeiro(), "BYTES type/truthiness");
        check(data.bytes->obterPropriedade("size").numero == 4, "size");
        check(data.bytes->executarMetodo("toHex", {}).texto == "00ff8041", "hex preserves zeros");
        check(data.bytes->executarMetodo("paraBase64", {}).texto == "AP+AQQ==", "base64");
        check(data.toString() == "[Bytes: 4]", "display must not decode");
        check(data == Value::fromBytes({0, 255, 128, 65}), "value equality");
        check(!(data == Value::fromBytes({0, 255, 128, 66})), "equal size different data");
        fails([&]
              { data.toJson(); }, JLErrorCode::TYPE);
        fails([&]
              { data.bytes->executarMetodo("toString", {Value::fromString("utf-8")}); }, JLErrorCode::TYPE);
        fails([&]
              { data.bytes->executarMetodo("toString", {}); }, JLErrorCode::ARGUMENT);
        fails([&]
              { data.bytes->executarMetodo("toHex", {Value::fromNumber(1)}); }, JLErrorCode::ARGUMENT);
        fails([&]
              { data.bytes->executarMetodo("toString", {Value::fromString("unknown")}); }, JLErrorCode::ARGUMENT);
        fails([&]
              { data.bytes->obterPropriedade("missing"); }, JLErrorCode::ARGUMENT);
        const Value empty = Value::fromBytes({});
        check(!empty.verdadeiro() && empty.bytes->executarMetodo("toBase64", {}).texto.empty(), "empty bytes");
        for (const auto &input : std::vector<std::vector<std::uint8_t>>{
                 {0xc0, 0x80}, {0xed, 0xa0, 0x80}, {0xf4, 0x90, 0x80, 0x80}, {0xe2, 0x82}, {0x80}})
            fails([&]
                  { ByteBuffer(input).executarMetodo("toString", {Value::fromString("utf8")}); }, JLErrorCode::TYPE);
        ByteBuffer unicode({0, 0x61, 0xc3, 0xa7, 0xf0, 0x9f, 0x98, 0x80});
        check(unicode.executarMetodo("paraTexto", {Value::fromString("utf-8")}).texto.size() == 8, "UTF8/NUL exact");
        fails([&]
              { unicode.executarMetodo("toString", {Value::fromString("ascii")}); }, JLErrorCode::TYPE);
        check(ByteBuffer({0x66}).executarMetodo("toBase64", {}).texto == "Zg==", "base64 padding 2");
        check(ByteBuffer({0x66, 0x6f}).executarMetodo("toBase64", {}).texto == "Zm8=", "base64 padding 1");
        check(ByteBuffer({0x66, 0x6f, 0x6f}).executarMetodo("toBase64", {}).texto == "Zm9v", "base64 no padding");
        std::weak_ptr<ByteBuffer> lifetime;
        {
            auto owner = Value::fromBytes({1, 2, 3});
            lifetime = owner.bytes;
            Value copy = owner;
            owner = Value::null();
            check(copy.bytes->data().size() == 3 && !lifetime.expired(), "copy retains storage");
        }
        check(lifetime.expired(), "buffer reclaimed");
        std::cout << "BYTES_UNIT_OK\n";
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
