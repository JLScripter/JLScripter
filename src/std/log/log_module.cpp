#include "std/log/log_module.hpp"
#include "std/log/log_safety.hpp"
#include "std/common/module_utils.hpp"
#include "runtime/core/module.hpp"
#include "runtime/files/file_service.hpp"
#include "runtime/text/utf8.hpp"
#include <openssl/rand.h>
#include <charconv>
#include <chrono>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <set>
#include <algorithm>
#include <mutex>
#include <sstream>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
namespace fs = std::filesystem;
namespace {
    using Files = jls::files::FileService;
    struct Settings {
        std::string file,
        format = "texto";
        int level = 1;
        std::size_t maxSize = 0,
        maxFiles = 5;
    };
    struct State {
        std::mutex mutex;
        Settings settings;
    };
    [[noreturn]] void fail(const std::string & text) {
        throw JLRuntimeError(JLErrorCode::FILE_OPERATION, "LogError: " + text, "log");
    }
    void guard(const fs::path & path) {
        fs::path current;
        for (const auto & part: fs::absolute(path)) {
            current /= part;
            std::error_code ec;
            const auto status = fs::symlink_status(current, ec);
            if (ec && ec != std::errc::no_such_file_or_directory) fail("nao foi possivel verificar caminho.");
            if (fs::is_symlink(status)) fail("links nao sao aceitos no caminho do log.");
            #ifdef _WIN32
            const auto attrs = GetFileAttributesW(current.c_str());
            if (attrs != INVALID_FILE_ATTRIBUTES &&(attrs & FILE_ATTRIBUTE_REPARSE_POINT)) fail("junction/reparse point no caminho do log.");
            #endif
        }
    }
    std::shared_ptr < std::mutex > pathMutex(const fs::path & path) {
        static std::mutex registryMutex;
        static std::map < std::string,
        std::weak_ptr < std::mutex >> registry;
        auto key = path.lexically_normal().generic_u8string();
        #ifdef _WIN32
        for (auto & c: key) if (c >= 'A' && c <= 'Z') c = static_cast < char >(c - 'A' + 'a');
        #endif
        std::lock_guard < std::mutex > lock(registryMutex);
        auto & weak = registry[key];
        auto result = weak.lock();
        if (!result) {
            result = std::make_shared < std::mutex >();
            weak = result;
        }
        return result;
    }
    std::string timestamp() {
        const auto now = std::chrono::system_clock::now();
        const auto raw = std::chrono::system_clock::to_time_t(now);
        std::tm utc {
    };
    #ifdef _WIN32
    gmtime_s(& utc, & raw);
    #else
    gmtime_r(& raw, & utc);
    #endif
    std::ostringstream out;
    out << std::put_time(& utc, "%Y-%m-%dT%H:%M:%S") << 'Z';
    return out.str();
}
int level(const std::string & text) {
    if (text == "debug") return 0;
    if (text == "info") return 1;
    if (text == "aviso" || text == "warning") return 2;
    if (text == "erro" || text == "error") return 3;
    throw JLRuntimeError(JLErrorCode::ARGUMENT, "LogConfigError: nivel desconhecido.", "log.level");
}
std::string format(const std::string & text) {
    if (text == "json") return text;
    if (text == "text" || text == "texto") return "texto";
    throw JLRuntimeError(JLErrorCode::ARGUMENT, "LogConfigError: formato deve ser json/texto/text.",
        "log.format");
}
std::size_t size(const Value & value) {
    double number = 0;
    if (value.tipo == ValueType::NUMBER) number = value.numero;
    else if (value.tipo == ValueType::STRING) {
        const auto & text = value.texto;
        std::size_t position = 0;
        while (position < text.size() && text[position] >= '0' && text[position] <= '9')++position;
        unsigned long long count = 0;
        const auto parsed = std::from_chars(text.data(), text.data() + position, count);
        if (parsed.ec != std::errc {
        }
        ||!position) throw JLRuntimeError(JLErrorCode::ARGUMENT,
        "LogConfigError: tamanho invalido.",
        "log.configure");
    auto suffix = text.substr(position);
    for (auto & c: suffix) c = static_cast < char >(std::toupper(static_cast < unsigned char >(c)));
    const auto multiplier = suffix.empty() || suffix == "B"?1ULL: suffix == "KB" || suffix == "KIB"?1024ULL: suffix == "MB" || suffix == "MIB"?1024ULL * 1024: suffix == "GB" || suffix == "GIB"?1024ULL * 1024 * 1024: 0;
    if (!multiplier || count > 1073741824ULL / multiplier) throw JLRuntimeError(JLErrorCode::ARGUMENT,
        

        "LogConfigError: tamanho excessivo/invalido.", "log.configure");
    number = static_cast < double >(count * multiplier);
} else throw JLRuntimeError(JLErrorCode::ARGUMENT, "LogConfigError: tamanho exige numero ou texto.",
    "log.configure");
if (!std::isfinite(number) || number < 0 || number > 1073741824 || std::floor(number) != number) throw JLRuntimeError(JLErrorCode::ARGUMENT,
    

    "LogConfigError: tamanho deve ser 0..1 GiB.", "log.configure");
return static_cast < std::size_t >(number);
}
fs::path resolve(const std::string & text) {
    const auto path = fs::absolute(Files::local().path(text, true)).lexically_normal();
    guard(path);
    return path;
}
void writable(const fs::path & path) {
    guard(path);
    if (fs::exists(path) &&!fs::is_regular_file(path)) fail("destino nao e arquivo regular.");
    std::ofstream out(path, std::ios::binary | std::ios::app);
    if (!out) fail("nao foi possivel abrir arquivo de log.");
    out.flush();
    out.close();
    if (!out) fail("falha ao fechar arquivo de log.");
}
void rotate(const fs::path & path, const Settings & settings) {
    const fs::path folder = fs::u8path(path.u8string() + ".jls-rotation");
    guard(folder);
    const auto index = folder / "index";
    const auto owner = "JLSLOG1 " + path.generic_u8string();
    std::vector < std::string > names;
    if (!fs::exists(folder)) {
        if (!fs::create_directory(folder)) fail("nao foi possivel criar pasta de rotacao.");
        Files::local().atomicWrite(index.u8string(), owner + "\n");
    }
    else {
        if (!fs::is_directory(folder) ||!fs::is_regular_file(index)) fail("pasta de rotacao existente nao pertence ao logger.");
        std::istringstream input(Files::local().readRaw(index.u8string(), 128 * 1024));
        std::string line;
        std::getline(input, line);
        if (line != owner) fail("identificador de rotacao incompativel.");
        while (std::getline(input, line)) {
            if (line.size() != 40 || line.rfind("jls-",
                0) != 0 || line.substr(36) != ".log" ||!std::all_of(line.begin() + 4,
                line.begin() + 36,
                [](unsigned char c) {
                    return (c >= '0' && c <= '9') ||(c >= 'a' && c <= 'f');
                })) fail("indice de rotacao invalido.");
            names.push_back(line);
            if (names.size() > 1001) fail("indice de rotacao excessivo.");
        }
    }
    unsigned char random[16];
    if (RAND_bytes(random, 16) != 1) fail("gerador de nomes temporarios indisponivel.");
    std::string name = "jls-";
    const char * hex = "0123456789abcdef";
    for (auto c: random) {
        name += hex[c >> 4];
        name += hex[c & 15];
    }
    name += ".log";
    const auto backup = folder / fs::u8path(name);
    if (!Files::local().move(path.u8string(),
        backup.u8string())) fail("falha ao rotacionar arquivo.");
    try {
        writable(path);
    } catch (...) {
        if (!fs::exists(path)) Files::local().move(backup.u8string(), path.u8string());
        throw;
    }
    names.push_back(name);
    std::string manifest = owner + "\n";
    for (const auto & item: names) manifest += item + "\n";
    Files::local().atomicWrite(index.u8string(), manifest);
    while (names.size() > settings.maxFiles) {
        const auto oldest = folder / fs::u8path(names.front());
        guard(oldest);
        if (fs::exists(oldest) &&!Files::local().remove(oldest.u8string())) fail("falha na retencao de logs.");
        names.erase(names.begin());
    }
    manifest = owner + "\n";
    for (const auto & item: names) manifest += item + "\n";
    Files::local().atomicWrite(index.u8string(), manifest);
}
Value write(const std::shared_ptr < State > & state, int severity, const std::string & name,
    const std::vector < Value > & args) {
    ModuleUtils::quantidade(args, 1, 2, "log." + name);
    const auto message = ModuleUtils::texto(args, 0, "log." + name);
    std::lock_guard < std::mutex > lock(state->mutex);
    const auto & settings = state->settings;
    if (severity < settings.level) return Value::fromBoolean(false);
    const auto time = timestamp();
    const auto clean = jls::logging::redact(message);
    const auto context = args.size() == 2?jls::logging::redact(args[1]): Value {
};
std::string line;
if (settings.format == "json") {
    auto event = std::make_shared < Object >();
    event->definir("nivel", Value::fromString(name));
    event->definir("mensagem", Value::fromString(clean));
    event->definir("tempo", Value::fromString(time));
    if (args.size() == 2) event->definir("contexto", context);
    line = Value::fromOwnedObject(event).toJson();
}
else {
    line = "[" + time + "] [" + name + "] " + clean;
    if (args.size() == 2) line += " " + context.toJson();
    for (auto & c: line) if (c == '\n' || c == '\r' || c == '\x1b') c = ' ';
}
if (!jls::utf8::valid(line) || line.size() > 1024 * 1024) throw JLRuntimeError(JLErrorCode::ARGUMENT,
    

    "LogSizeError: evento UTF-8 invalido ou maior que 1 MiB.", "log");
line += '\n';
if (!settings.file.empty()) {
    const auto path = resolve(settings.file);
    const auto shared = pathMutex(path);
    std::lock_guard < std::mutex > fileLock(* shared);
    guard(path);
    if (settings.maxSize) {
        if (line.size() > settings.maxSize) fail("registro excede tamanhoMaximo.");
        if (fs::exists(path) && fs::file_size(path) > settings.maxSize - line.size()) rotate(path,
            settings);
    }
    std::ofstream out(path, std::ios::binary | std::ios::app);
    if (!out) fail("nao foi possivel abrir log.");
    out.write(line.data(), static_cast < std::streamsize >(line.size()));
    out.flush();
    out.close();
    if (!out) fail("falha de escrita/fechamento do log.");
}
static std::mutex consoleMutex;
{
    std::lock_guard < std::mutex > console(consoleMutex);
    (severity >= 3?std::cerr: std::cout) << line;
}
return Value::fromBoolean(true);
}
}
Module * LogModule::criar() {
    auto * module = new Module("log");
    auto state = std::make_shared < State >();
    module->definirNativo("debug", [state](const std::vector < Value > & a) {
        return write(state, 0, "debug", a);
        });
    module->definirNativo("info", [state](const std::vector < Value > & a) {
        return write(state, 1, "info", a);
        });
    module->definirNativo("aviso", [state](const std::vector < Value > & a) {
        return write(state, 2, "aviso", a);
        });
    module->definirNativo("erro", [state](const std::vector < Value > & a) {
        return write(state, 3, "erro", a);
        });
    module->definirNativo("configurar", [state](const std::vector < Value > & a) {
        ModuleUtils::quantidade(a, 1, 1,
            "log.configure"); if (a[0].tipo != ValueType::OBJECT ||!a[0].objeto) throw JLRuntimeError(JLErrorCode::ARGUMENT,
                

            "Configuracao deve ser objeto.", "log.configure"); std::lock_guard < std::mutex > lock(state->mutex); auto next = state->settings; std::set < std::string > seen; for (const auto & field: a[0].objeto->itens()) {
            auto name = field.first; if (name == "arquivo") name = "file"; if (name == "nivel") name = "level"; if (name == "formato") name = "format"; if (name == "tamanhoMaximo") name = "maxSize"; if (name == "arquivosMaximos") name = "maxFiles"; if (!seen.insert(name).second) throw JLRuntimeError(JLErrorCode::ARGUMENT,
                

                "Opcao log duplicada.", "log.configure"); const auto & v = field.second; if (name == "maxSize") next.maxSize = size(v); else if (name == "maxFiles") {
                if (v.tipo != ValueType::NUMBER ||!std::isfinite(v.numero) || v.numero < 1 || v.numero > 1000 || std::floor(v.numero) != v.numero) throw JLRuntimeError(JLErrorCode::ARGUMENT,
                    

                    "maxFiles exige inteiro 1..1000.", "log.configure"); next.maxFiles = static_cast < std::size_t >(v.numero);
                } else {
                    if (v.tipo != ValueType::STRING) throw JLRuntimeError(JLErrorCode::ARGUMENT,
                        "Opcao log exige texto.", "log.configure"); if (name == "file") next.file = v.texto; else if (name == "level") next.level = level(v.texto); else if (name == "format") next.format = format(v.texto); else throw JLRuntimeError(JLErrorCode::ARGUMENT,
                            

                        "Opcao de log desconhecida.", "log.configure");
                }
            }
            if (!next.file.empty()) {
                auto path = resolve(next.file); auto shared = pathMutex(path); std::lock_guard < std::mutex > fileLock(* shared); writable(path); next.file = path.u8string();
            }
            state->settings = std::move(next); return Value::fromBoolean(true);
        });
    module->definirAliasNativo("configure", "configurar");
    module->definirNativo("arquivo", [state](const std::vector < Value > & a) {
        ModuleUtils::quantidade(a, 1, 1,
            "log.file"); const auto path = resolve(ModuleUtils::texto(a, 0,
            "log.file")); std::lock_guard < std::mutex > lock(state->mutex); auto shared = pathMutex(path); std::lock_guard < std::mutex > fileLock(* shared); writable(path); state->settings.file = path.u8string(); return Value::fromBoolean(true);
        });
    module->definirNativo("nivel", [state](const std::vector < Value > & a) {
        ModuleUtils::quantidade(a, 1, 1, "log.level"); auto text = ModuleUtils::texto(a, 0,
            "log.level"); auto value = level(text); std::lock_guard < std::mutex > lock(state->mutex); state->settings.level = value; return Value::fromString(text);
        });
    module->definirNativo("formato", [state](const std::vector < Value > & a) {
        ModuleUtils::quantidade(a, 1, 1, "log.format"); auto text = ModuleUtils::texto(a, 0,
            "log.format"); auto value = format(text); std::lock_guard < std::mutex > lock(state->mutex); state->settings.format = value; return Value::fromString(text);
        });
    module->definirAliasNativo("warning", "aviso");
    module->definirAliasNativo("error", "erro");
    module->definirAliasNativo("file", "arquivo");
    module->definirAliasNativo("level", "nivel");
    module->definirAliasNativo("format", "formato");
    return module;
}
