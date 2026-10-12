#include "std/log/log_module.hpp"

#include "std/common/module_utils.hpp"
#include "runtime/core/module.hpp"

#include <chrono>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <mutex>
#include <sstream>
#include <unordered_map>

namespace
{
struct LogState
{
    std::mutex mutex;
    std::string arquivo;
    std::string formato = "texto";
    int nivel = 1;
};

std::string agora()
{
    const auto instante = std::chrono::system_clock::now();
    const std::time_t tempo = std::chrono::system_clock::to_time_t(instante);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &tempo);
#else
    localtime_r(&tempo, &local);
#endif
    std::ostringstream saida;
    saida << std::put_time(&local, "%Y-%m-%dT%H:%M:%S");
    return saida.str();
}

std::string escapar(const std::string &texto)
{
    static constexpr char hexadecimal[] = "0123456789abcdef";
    std::string saida;
    for (unsigned char c : texto)
    {
        switch (c)
        {
        case '\\': saida += "\\\\"; break;
        case '"': saida += "\\\""; break;
        case '\b': saida += "\\b"; break;
        case '\f': saida += "\\f"; break;
        case '\n': saida += "\\n"; break;
        case '\r': saida += "\\r"; break;
        case '\t': saida += "\\t"; break;
        default:
            if (c < 0x20)
            {
                saida += "\\u00";
                saida += hexadecimal[c >> 4];
                saida += hexadecimal[c & 0x0f];
            }
            else saida.push_back(static_cast<char>(c));
        }
    }
    return saida;
}

Value registrar(const std::shared_ptr<LogState> &estado, int nivel,
                const std::string &nome, const std::vector<Value> &argumentos)
{
    ModuleUtils::quantidade(argumentos, 1, 2, "log." + nome);
    const std::string mensagem = ModuleUtils::texto(argumentos, 0, "log." + nome);
    if (nivel < estado->nivel) return Value::fromBoolean(false);
    const std::string tempo = agora();
    const std::string contexto = argumentos.size() == 2 ? argumentos[1].toJson() : "";
    std::string linha;
    if (estado->formato == "json")
    {
        linha = "{\"nivel\":\"" + nome + "\",\"mensagem\":\"" + escapar(mensagem) +
                "\",\"tempo\":\"" + tempo + "\"";
        if (!contexto.empty()) linha += ",\"contexto\":" + contexto;
        linha += "}";
    }
    else
    {
        linha = "[" + tempo + "] [" + nome + "] " + mensagem;
        if (!contexto.empty()) linha += " " + contexto;
    }

    std::lock_guard<std::mutex> trava(estado->mutex);
    std::ostream &console = nivel >= 3 ? std::cerr : std::cout;
    console << linha << '\n';
    if (!estado->arquivo.empty())
    {
        std::ofstream arquivo(estado->arquivo, std::ios::binary | std::ios::app);
        if (!arquivo) throw std::runtime_error("#log não conseguiu abrir '" + estado->arquivo + "'.");
        arquivo << linha << '\n';
    }
    return Value::fromBoolean(true);
}
}

Module *LogModule::criar()
{
    auto *log = new Module("log");
    auto estado = std::make_shared<LogState>();
    log->definirNativo("debug", [estado](const std::vector<Value> &a) { return registrar(estado, 0, "debug", a); });
    log->definirNativo("info", [estado](const std::vector<Value> &a) { return registrar(estado, 1, "info", a); });
    log->definirNativo("aviso", [estado](const std::vector<Value> &a) { return registrar(estado, 2, "aviso", a); });
    log->definirNativo("erro", [estado](const std::vector<Value> &a) { return registrar(estado, 3, "erro", a); });
    log->definirNativo("arquivo", [estado](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "log.arquivo");
        estado->arquivo = ModuleUtils::texto(a, 0, "log.arquivo");
        std::ofstream teste(estado->arquivo, std::ios::binary | std::ios::app);
        if (!teste) throw std::runtime_error("#log.arquivo não conseguiu abrir '" + estado->arquivo + "'.");
        return Value::fromBoolean(true);
    });
    log->definirNativo("nivel", [estado](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "log.nivel");
        const std::string nome = ModuleUtils::texto(a, 0, "log.nivel");
        static const std::unordered_map<std::string, int> niveis{{"debug", 0}, {"info", 1}, {"aviso", 2},
                                                                 {"warning", 2}, {"erro", 3}, {"error", 3}};
        const auto encontrado = niveis.find(nome);
        if (encontrado == niveis.end()) throw std::runtime_error("#log.nivel aceita debug, info, aviso ou erro.");
        estado->nivel = encontrado->second;
        return Value::fromString(nome);
    });
    log->definirNativo("formato", [estado](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "log.formato");
        const std::string formato = ModuleUtils::texto(a, 0, "log.formato");
        if (formato != "texto" && formato != "text" && formato != "json")
            throw std::runtime_error("#log.formato aceita 'texto/text' ou 'json'.");
        estado->formato = formato == "text" ? "texto" : formato;
        return Value::fromString(formato);
    });
    log->definirAliasNativo("warning", "aviso");
    log->definirAliasNativo("error", "erro");
    log->definirAliasNativo("file", "arquivo");
    log->definirAliasNativo("level", "nivel");
    log->definirAliasNativo("format", "formato");
    return log;
}
