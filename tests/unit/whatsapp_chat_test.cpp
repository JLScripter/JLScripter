#include "std/whatsapp/whatsapp_link.hpp"
#include "diagnostics/runtime_error.hpp"
#include <iostream>
#include <stdexcept>
#include <vector>

int main()
{
    try
    {
        std::vector<std::string> opened;
        Module module("whatsapp");
        WhatsAppLink::registerMethods(module, [&](const auto &url) { opened.push_back(url); });
        const auto phone = Value::fromString("+55 (11) 99999-9999");
        const auto message = Value::fromString("Ol\xC3\xA1, Lucas! \xF0\x9F\x9A\x80");
        const std::string expected = "https://wa.me/5511999999999?text=Ol%C3%A1%2C%20Lucas!%20%F0%9F%9A%80";
        const auto check = [](bool condition) { if (!condition) throw std::runtime_error("WhatsApp chat contract failed"); };
        check(module.executarNativo("link", std::vector<Value>{phone}).texto == "https://wa.me/5511999999999");
        check(opened.empty());
        for (const auto &name : {"chat", "open", "abrir", "abrirConversa", "openChat"})
        {
            const auto result = module.executarNativo(name, std::vector<Value>{phone, message});
            check(result.tipo == ValueType::STRING && result.texto == expected && opened.back() == expected);
        }
        CallArguments named;
        named.named.emplace("telefone", phone);
        named.named.emplace("mensagem", message);
        check(module.executarNativo("chat", named).texto == expected);
        check(opened.size() == 6);
        const auto encoded = module.executarNativo("link", std::vector<Value>{phone, Value::fromString("A&B\n#C + D")});
        check(encoded.texto == "https://wa.me/5511999999999?text=A%26B%0A%23C%20%2B%20D");
        try { module.executarNativo("chat", std::vector<Value>{Value::fromString("invalid")}); return 2; }
        catch (const JLRuntimeError &error) { check(error.code == JLErrorCode::ARGUMENT); }
        check(opened.size() == 6);
        std::cout << "WHATSAPP_CHAT_MOCK_OK: URL encoding, PT/EN opening aliases, named arguments and invalid phone\n";
        return 0;
    }
    catch (const std::exception &error) { std::cerr << error.what() << '\n'; return 1; }
}
