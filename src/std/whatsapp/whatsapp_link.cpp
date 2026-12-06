#include "std/whatsapp/whatsapp_link.hpp"

#include "platform/external_url.hpp"
#include "diagnostics/runtime_error.hpp"

#include <stdexcept>
#include <utility>

namespace {
    std::string normalizePhone(const std::string & phone) {
        std::string digits;
        for (const unsigned char ch: phone) {
            if (ch >= '0' && ch <= '9')
            digits.push_back(static_cast < char >(ch));
            else if (ch != '+' && ch != '(' && ch != ')' && ch != '-' && ch != '.' && ch != ' ' && ch != '\t')
            throw JLRuntimeError(JLErrorCode::ARGUMENT,
                "WhatsAppLinkError: telefone deve conter digitos e separadores, nunca letras, URL ou ramal.", "whatsapp.link", "phone");
        }
        if (digits.size() < 8 || digits.size() > 15 || digits.front() == '0')
        throw JLRuntimeError(JLErrorCode::ARGUMENT,
            "WhatsAppLinkError: informe telefone internacional com DDI, de 8 a 15 digitos, sem zero inicial (ex.: 5511999999999).", "whatsapp.link", "phone");
        return digits;
    }

    // Matches JavaScript encodeURIComponent for UTF-8 text, including emoji.
    std::string encodeMessage(const std::string & message) {
        static constexpr char hex[] = "0123456789ABCDEF";
        std::string encoded;
        encoded.reserve(message.size());
        for (const unsigned char ch: message) {
            const bool safe =(ch >= 'a' && ch <= 'z') ||(ch >= 'A' && ch <= 'Z') ||
            (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' || ch == '.' ||
            ch == '!' || ch == '~' || ch == '*' || ch == '\'' || ch == '(' || ch == ')';
            if (safe)
            encoded.push_back(static_cast < char >(ch));
            else {
                encoded.push_back('%');
                encoded.push_back(hex[ch >> 4]);
                encoded.push_back(hex[ch & 15]);
            }
        }
        return encoded;
    }

    FunctionSpec linkSpec(const std::string & name, const std::string & alias) {
        FunctionSpec spec;
        spec.name = name;
        spec.aliases = {
            alias
        };
        spec.parameters = {
            ParameterSpec("phone", {
                ValueType::STRING
                }),
            ParameterSpec("message", {
                ValueType::STRING
                })
        };
        spec.parameters[0].aliases = {
            "telefone",
            "numero"
        };
        spec.parameters[1].aliases = {
            "texto",
            "mensagem"
        };
        spec.parameters[1].optional(Value::fromString(""));
        spec.returns.types = {
            ValueType::STRING
        };
        return spec;
    }

    std::string makeLink(const std::vector < Value > & arguments) {
        const std::string url = "https://wa.me/" + normalizePhone(arguments[0].texto);
        return arguments[1].texto.empty()?url: url + "?text=" + encodeMessage(arguments[1].texto);
    }
}

std::string WhatsAppLink::normalizeNumber(const std::string & phone) {
    return normalizePhone(phone);
}

void WhatsAppLink::registerMethods(Module & module, UrlOpener opener) {
    if (!opener) opener = ExternalUrl::open;
    auto link = linkSpec("link", "ligacao");
    link.documentation = "Gera URL wa.me sem API, token ou QR. Preenche texto; nao envia automaticamente nem anexa arquivos.";
    module.definirNativo(std::move(link), [](const std::vector < Value > & arguments) {
        return Value::fromString(makeLink(arguments));
        });
    auto open = linkSpec("open", "abrir");
    open.documentation = "Abre/prepara a conversa no WhatsApp com a mensagem. Retorna String com a URL gerada; nao envia automaticamente.";
    module.definirNativo(std::move(open),
        [openUrl = std::move(opener)](const std::vector < Value > & arguments) {
            const auto url = makeLink(arguments);
            openUrl(url);
            return Value::fromString(url);
        });
    module.definirAliasNativo("chat", "open");
    module.definirAliasNativo("abrirConversa", "open");
    module.definirAliasNativo("openChat", "open");
}
