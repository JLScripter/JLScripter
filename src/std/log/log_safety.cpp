#include "std/log/log_safety.hpp"
#include "std/common/module_utils.hpp"
#include <set>
#include <cmath>
namespace jls::logging {
    namespace {
        std::string key(std::string value) {
            std::string out;
            for (unsigned char c: value) if (c != '_' && c != '-' && c != ' ') out += static_cast < char >(std::tolower(c));
            return out;
        }
        bool sensitive(const std::string & name) {
            static const std::set < std::string > fields = {
                "senha",
                "password",
                "passwd",
                "pwd",
                "token",
                "accesstoken",
                "refreshtoken",
                "apikey",
                "authorization",
                "proxyauthorization",
                "cookie",
                "setcookie",
                "secret",
                "clientsecret",
                "credentials",
                "credenciais",
                "databaseurl",
                "connectionstring"
            };
            return fields.count(key(name));
        }
        struct Filter {
            std::size_t bytes = 0,
            nodes = 0;
            std::set < const void * > active;
            void consume(std::size_t count) {
                if (count > 1024U * 1024 - bytes) throw JLRuntimeError(JLErrorCode::ARGUMENT,
                    "LogSizeError: evento excede 1 MiB.", "log");
                bytes += count;
            }
            Value apply(const Value & value, unsigned depth) {
                if (depth > 16 ||++nodes > 4096) throw JLRuntimeError(JLErrorCode::ARGUMENT,
                    "LogSizeError: contexto excede profundidade/quantidade de campos.", "log");
                if (value.tipo == ValueType::STRING) {
                    consume(value.texto.size());
                    return Value::fromString(redact(value.texto));
                }
                if (value.tipo == ValueType::OBJECT || value.tipo == ValueType::LISTA) {
                    const void * identity = value.tipo == ValueType::OBJECT?static_cast < const void * >(value.objeto): static_cast < const void * >(value.lista);
                    if (!identity ||!active.insert(identity).second) throw JLRuntimeError(JLErrorCode::ARGUMENT,
                        

                        "LogContextError: contexto ciclico ou invalido.", "log");
                    Value result;
                    if (value.tipo == ValueType::OBJECT) {
                        auto object = std::make_shared < Object >();
                        for (const auto & name: value.objeto->ordem()) {
                            consume(name.size());
                            object->definir(name,
                                sensitive(name)?Value::fromString("[REDACTED]"): apply(value.objeto->obter(name),
                                    
                                    depth + 1));
                        }
                        result = Value::fromOwnedObject(object);
                    }
                    else {
                        auto list = std::make_shared < List >();
                        for (const auto & item: value.lista->valores) list->adicionar(apply(item,
                            depth + 1));
                        result = Value::fromOwnedLista(list);
                    }
                    active.erase(identity);
                    return result;
                }
                if (value.tipo == ValueType::NATIVE_OBJECT) {
                    consume(64);
                    return Value::fromString("[" +(value.nativo?value.nativo->tipo(): std::string("native")) + "]");
                }
                if (value.tipo == ValueType::BYTES) {
                    consume(16);
                    return Value::fromString("[BYTES]");
                }
                if (value.tipo == ValueType::FUNCTION || value.tipo == ValueType::MODULE) return Value::fromString("[runtime object]");
                if (value.tipo == ValueType::NUMBER &&!std::isfinite(value.numero)) return Value::null();
                return value;
            }
        };
    }
    std::string redact(const std::string & text) {
        if (text.size() > 1024U * 1024) throw JLRuntimeError(JLErrorCode::ARGUMENT,
            "LogSizeError: mensagem excede 1 MiB.", "log");
        std::string result;
        result.reserve(text.size());
        for (std::size_t i = 0; i < text.size();) {
            const auto start = i;
            if (!std::isalpha(static_cast < unsigned char >(text[i]))) {
                result += text[i++];
                continue;
            }
            auto end = i;
            while (end < text.size() &&(std::isalnum(static_cast < unsigned char >(text[end])) || text[end] == '_' || text[end] == '-' || text[end] == '.'))++end;
            const auto name = text.substr(start, end - start);
            if (text.compare(end, 3, "://") == 0) {
                const auto finish = text.find_first_of("/ \t\r\n?#", end + 3);
                const auto at = text.find('@', end + 3);
                if (at != std::string::npos &&(finish == std::string::npos || at < finish)) {
                    result += name + "://[REDACTED]@";
                    i = at + 1;
                    continue;
                }
            }
            auto separator = end;
            if (separator < text.size() &&(text[separator] == '\'' || text[separator] == '"'))++separator;
            while (separator < text.size() &&(text[separator] == ' ' || text[separator] == '\t'))++separator;
            if (sensitive(name) && separator < text.size() &&(text[separator] == ':' || text[separator] == '=')) {
                auto value = separator + 1;
                while (value < text.size() &&(text[value] == ' ' || text[value] == '\t'))++value;
                auto finish = value;
                const auto normalized = key(name);
                if ((normalized == "authorization" || normalized == "proxyauthorization" || normalized == "cookie" || normalized == "setcookie") && text[separator] == ':') {
                    finish = text.find_first_of("\r\n", value);
                    if (finish == std::string::npos) finish = text.size();
                }
                else if (value < text.size() &&(text[value] == '\'' || text[value] == '"')) {
                    const auto quote = text[value++];
                    finish = value;
                    while (finish < text.size()) {
                        if (text[finish] == '\\' && finish + 1 < text.size()) {
                            finish += 2;
                            continue;
                        }
                        if (text[finish] == quote) break;
                        ++finish;
                    }
                }
                else {
                    finish = text.find_first_of(" \t\r\n&;,]}", value);
                    if (finish == std::string::npos) finish = text.size();
                }
                result += text.substr(start, value - start);
                result += "[REDACTED]";
                i = finish;
                continue;
            }
            result += name;
            i = end;
        }
        return result;
    }
    Value redact(const Value & value) {
        return Filter {
    }.apply(value, 0);
}
}
