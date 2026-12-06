#include "std/fs/fs_operations.hpp"
#include "runtime/files/file_service.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include "diagnostics/runtime_error.hpp"
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <regex>
#include <random>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace fs = std::filesystem;
namespace {
    using jls::files::FileService;
    fs::path path(const std::string & text, bool write = false) {
        return FileService::local().path(text, write);
    }
    void check(const std::error_code & error, const std::string & operation,
        const fs::path & target) {
        if (error) jls::files::fail(error, "fs." + operation, target);
    }
    bool linked(const fs::path & target) {
        #ifdef _WIN32
        const auto attributes = GetFileAttributesW(target.c_str());
        if (attributes != INVALID_FILE_ATTRIBUTES &&(attributes & FILE_ATTRIBUTE_REPARSE_POINT)) return true;
        #endif
        std::error_code error;
        return fs::is_symlink(fs::symlink_status(target, error));
    }
    void safeRemoval(const fs::path & target) {
        std::error_code error;
        auto absolute = fs::absolute(target, error).lexically_normal();
        check(error, "removerPasta", target);
        for (auto cursor = absolute; !cursor.empty(); cursor = cursor.parent_path()) {
            if (linked(cursor)) jls::files::error("FilePathError",
                "Remocao recursiva nao aceita links ou junctions.", "fs.removerPasta", target);
            if (cursor == cursor.root_path()) break;
        }
        const auto canonical = fs::weakly_canonical(absolute, error);
        check(error, "removerPasta", target);
        if (canonical == canonical.root_path() || jls::system::PermissionBroker::within(fs::current_path(),
            

            canonical))
        jls::files::error("FilePathError",
            "Nao e permitido remover raiz, diretorio atual ou seus ancestrais.", "fs.removerPasta", target);
        for (const char * name: {
            "USERPROFILE",
            "HOME",
            "SystemRoot",
            "ProgramFiles",
            "ProgramFiles(x86)"
            }) {
            const auto value = std::getenv(name);
            if (!value ||! * value) continue;
            const auto critical = fs::weakly_canonical(fs::u8path(value), error);
            check(error, "removerPasta", target);
            const bool system = std::string(name) != "USERPROFILE" && std::string(name) != "HOME";
            if (jls::system::PermissionBroker::within(critical,
                canonical) ||(system && jls::system::PermissionBroker::within(canonical, critical)))
            jls::files::error("FilePathError", "Diretorio protegido contra remocao.",
                "fs.removerPasta", target);
        }
    }
    std::vector < Value > options(const Value & value) {
        FunctionSpec spec;
        spec.name = "fs.opcoes";
        ParameterSpec recursive("recursivo", {
            ValueType::BOOLEAN
            });
        recursive.aliases = {
            "recursive"
        };
        recursive.optional(Value::fromBoolean(false));
        ParameterSpec extension("extensao", {
            ValueType::STRING
            });
        extension.aliases = {
            "extension"
        };
        extension.optional(Value::fromString(""));
        spec.parameters = {
            recursive,
            extension
        };
        CallArguments fields;
        if (value.tipo != ValueType::OBJECT ||!value.objeto) throw std::invalid_argument("fs: opcoes devem ser objeto.");
        for (const auto & field: value.objeto->itens()) fields.named.emplace(field);
        return spec.bind(fields);
    }
    std::regex globPattern(const std::string & pattern) {
        if (pattern.size() > 4096) throw std::invalid_argument("fs.glob: padrao excede 4096 bytes.");
        std::string regex = "^";
        for (std::size_t i = 0; i < pattern.size(); ++i) {
            const char c = pattern[i];
            if (c == '*') {
                if (i + 1 < pattern.size() && pattern[i + 1] == '*') {
                    ++i;
                    if (i + 1 < pattern.size() && pattern[i + 1] == '/') {
                        ++i;
                        regex += "(?:.*/)?";
                    } else regex += ".*";
                } else regex += "[^/]*";
            } else if (c == '?') regex += "[^/]";
            else {
                if (std::string(".[]{}()+^$|\\").find(c) != std::string::npos) regex += '\\';
                regex += c;
            }
        }
        return std::regex(regex + "$", std::regex::ECMAScript);
    }
    std::vector < fs::path > entries(const fs::path & root, bool recursive) {
        std::error_code error;
        std::vector < fs::path > result;
        if (!fs::is_directory(root, error)) jls::files::error("FileNotFoundError",
            "Diretorio nao encontrado.", "fs.listar", root);
        if (recursive) {
            for (fs::recursive_directory_iterator it(root, fs::directory_options::none, error),
                end; !error && it != end; it.increment(error)) {
                if (linked(it->path())) it.disable_recursion_pending();
                result.push_back(it->path());
                if (result.size() > FileService::listLimit) jls::files::error("FileSizeError",
                    "Listagem excede 65536 itens.", "fs.listar", root);
            }
        } else {
            for (fs::directory_iterator it(root, error),
                end; !error && it != end; it.increment(error)) {
                result.push_back(it->path());
                if (result.size() > FileService::listLimit) jls::files::error("FileSizeError",
                    "Listagem excede 65536 itens.", "fs.listar", root);
            }
        }
        check(error, "listar", root);
        std::sort(result.begin(), result.end());
        return result;
    }
    Value listPaths(const std::vector < fs::path > & paths,
        const std::function < bool(const fs::path &) > & accept) {
        auto result = std::make_shared < List >();
        for (const auto & entry: paths) if (accept(entry)) result->adicionar(Value::fromString(entry.u8string()));
        return Value::fromOwnedLista(result);
    }
}
bool FsOperations::recursiveRemoval(const Value & value) {
    FunctionSpec spec;
    spec.name = "fs.removerPasta.opcoes";
    ParameterSpec recursive("recursivo", {
        ValueType::BOOLEAN
        });
    recursive.aliases = {
        "recursive"
    };
    recursive.optional(Value::fromBoolean(false));
    spec.parameters = {
        recursive
    };
    if (value.tipo != ValueType::OBJECT ||!value.objeto) throw JLRuntimeError(JLErrorCode::ARGUMENT,
        "fs: opcoes devem ser objeto.", spec.name);
    CallArguments fields;
    for (const auto & entry: value.objeto->itens()) fields.named.emplace(entry);
    return spec.bind(fields)[0].booleano;
}
bool FsOperations::createDirectory(const std::string & value, bool recursive) {
    const auto target = path(value, true);
    std::error_code error;
    const auto made = recursive?fs::create_directories(target, error): fs::create_directory(target,
        error);
    check(error, "criarPasta", target);
    return made;
}
Value FsOperations::listNames(const std::string & value) {
    auto result = std::make_shared < List >();
    for (const auto & entry: entries(path(value),
        false)) result->adicionar(Value::fromString(entry.filename().u8string()));
    return Value::fromOwnedLista(std::move(result));
}
bool FsOperations::copyDirectory(const std::string & from, const std::string & to) {
    const auto source = path(from),
    destination = path(to, true);
    std::error_code error;
    if (linked(source)) jls::files::error("FilePathError",
        "Copia de pasta nao aceita links ou junctions.", "fs.folder.copy", source);
    if (!fs::is_directory(source, error)) {
        check(error, "folder.copy", source);
        jls::files::error("FileTypeError", "Origem deve ser uma pasta existente.", "fs.folder.copy",
            source);
    }
    const auto canonical = fs::weakly_canonical(source, error);
    check(error, "folder.copy", source);
    const auto finalPath = fs::weakly_canonical(destination, error);
    check(error, "folder.copy", destination);
    if (jls::system::PermissionBroker::within(finalPath, canonical))
    jls::files::error("FilePathError",
        "A copia recursiva nao pode ter destino dentro da propria origem.", "fs.folder.copy", destination);
    if (fs::exists(destination, error)) jls::files::error("FileExistsError",
        "Destino da copia de pasta ja existe.", "fs.folder.copy", destination);
    check(error, "folder.copy", destination);
    for (const auto & entry: entries(source, true)) if (linked(entry))
    jls::files::error("FilePathError", "Copia de pasta nao segue links ou junctions.",
        "fs.folder.copy", entry);
    if (!destination.parent_path().empty()) fs::create_directories(destination.parent_path(),
        error);
    check(error, "folder.copy", destination);
    fs::copy(source, destination, fs::copy_options::recursive, error);
    check(error, "folder.copy", source);
    return true;
}
bool FsOperations::movePath(const std::string & from, const std::string & to) {
    const auto source = path(from, true),
    destination = path(to, true);
    std::error_code error;
    if (!fs::is_directory(source, error)) {
        if (error && error != std::errc::no_such_file_or_directory) check(error, "mover", source);
        return FileService::local().move(from, to);
    }
    safeRemoval(source);
    const auto canonical = fs::weakly_canonical(source, error);
    check(error, "mover", source);
    const auto finalPath = fs::weakly_canonical(destination, error);
    check(error, "mover", destination);
    if (jls::system::PermissionBroker::within(finalPath,
        canonical)) jls::files::error("FilePathError", "Destino dentro da origem.", "fs.mover",
        destination);
    if (fs::exists(destination, error)) jls::files::error("FileExistsError", "Destino ja existe.",
        "fs.mover", destination);
    check(error, "mover", destination);
    if (!destination.parent_path().empty()) fs::create_directories(destination.parent_path(),
        error);
    check(error, "mover", destination);
    fs::rename(source, destination, error);
    check(error, "mover", source);
    return true;
}
std::string FsOperations::currentDirectory() {
    std::error_code error;
    const auto current = fs::current_path(error);
    check(error, "cwd", {
    });
return current.u8string();
}
std::string FsOperations::changeDirectory(const std::string & value) {
    const auto target = path(value);
    std::error_code error;
    fs::current_path(target, error);
    check(error, "chdir", target);
    return currentDirectory();
}
std::uintmax_t FsOperations::removeDirectory(const std::string & value, bool recursive) {
    const auto target = path(value, true);
    safeRemoval(target);
    std::error_code error;
    if (!fs::exists(target, error)) {
        check(error, "removerPasta", target);
        return false;
    }
    if (!fs::is_directory(target, error)) jls::files::error("FileTypeError",
        "O caminho nao e uma pasta.", "fs.removerPasta", target);
    if (recursive) {
        // Check the entire tree before deleting anything; never traverse junctions.
        for (const auto & entry: entries(target,
            true)) if (linked(entry)) jls::files::error("FilePathError",
            "Pasta contem link ou junction; nada foi removido.", "fs.removerPasta", entry);
        const auto removed = fs::remove_all(target, error);
        check(error, "removerPasta", target);
        return removed;
    }
    const bool removed = fs::remove(target, error);
    check(error, "removerPasta", target);
    return removed;
}
void FsOperations::registerMethods(Module & module) {
    using Method = std::function < Value(const std::vector < Value > &) >;
    const auto add = [&](const std::string & name, const std::string & alias,
        std::vector < ParameterSpec > parameters, Method method) {
        FunctionSpec spec;
        spec.name = name;
        if (alias != name) spec.aliases = {
            alias
        };
        spec.parameters = std::move(parameters);
        module.definirNativo(std::move(spec), std::move(method));
    };
    const auto text = [](const char * name) {
        return ParameterSpec(name, {
            ValueType::STRING
            });
    };
    const auto config = []() {
        ParameterSpec p("options", {
            ValueType::OBJECT
            });
        p.aliases = {
            "opcoes"
        };
        p.optional(Value::fromObject(new Object()));
        return p;
    };
    add("criarArquivo", "createFile", {
        text("path")
        }, [](const auto & args) {
            return Value::fromBoolean(FileService::local().create(args[0].texto));
        });
    for (const auto & entry: std::vector < std::pair < std::string, std::string >> {
        {
            "eArquivo",
            "isFile"
            },
            {
                "ePasta",
                "isDirectory"
            },
            {
                "eLink",
                "isLink"
            }
        }) {
        add(entry.first, entry.second, {
            text("path")
            }, [name = entry.first](const auto & args) {
                const auto target = path(args[0].texto); std::error_code error;
                const bool result = name == "eLink"?linked(target): name == "eArquivo"?fs::is_regular_file(target,
                    

                    error): fs::is_directory(target, error);
                if (error != std::errc::no_such_file_or_directory) check(error, name, target);
                return Value::fromBoolean(result);
            });
    }
    add("criarPasta", "mkdir", {
        text("path"),
        config()
        }, [](const auto & args) {
            const auto values = options(args[1]);
            const bool made = createDirectory(args[0].texto, values[0].booleano);
            return Value::fromBoolean(made || FileService::local().info(args[0].texto).type == "directory");
        });
    add("removerPasta", "rmdir", {
        text("path"),
        config()
        }, [](const auto & args) {
            return Value::fromBoolean(removeDirectory(args[0].texto, recursiveRemoval(args[1])));
        });
    add("listar", "list", {
        text("path"),
        config()
        }, [](const auto & args) {
            const auto values = options(args[1]); const auto root = path(args[0].texto);
            return listPaths(entries(root, values[0].booleano), [&](const auto & entry) {
                return values[1].texto.empty() || entry.extension().u8string() == values[1].texto;
                });
        });
    add("buscar", "find", {
        text("path"),
        text("pattern")
        }, [](const auto & args) {
            const auto root = path(args[0].texto); const auto pattern = globPattern(args[1].texto);
            return listPaths(entries(root, true), [&](const auto & entry) {
                return std::regex_match(entry.filename().u8string(),
                    pattern) || std::regex_match(entry.lexically_relative(root).generic_u8string(),
                    pattern);
                });
        });
    add("glob", "glob", {
        text("pattern")
        }, [](const auto & args) {
            auto pattern = fs::u8path(args[0].texto).generic_u8string(); const auto wildcard = pattern.find_first_of("*?");
            if (wildcard == std::string::npos) {
                const auto exact = path(pattern); return listPaths(fs::exists(exact)?std::vector < fs::path > {
                    exact
                    }
                    : std::vector < fs::path > {
                }, [](const auto &) {
                    return true;
                });
        }
        const auto slash = pattern.rfind('/',
            wildcard); const auto root = path(slash == std::string::npos?".": pattern.substr(0,
            slash + 1));
        const auto matcher = globPattern(slash == std::string::npos?pattern: pattern.substr(slash + 1));
        return listPaths(entries(root, true), [&](const auto & entry) {
            return std::regex_match(entry.lexically_relative(root).generic_u8string(), matcher);
            });
    });
add("normalizar", "normalize", {
    text("path")
    }, [](const auto & args) {
        return Value::fromString(path(args[0].texto).lexically_normal().u8string());
    });
add("base", "basename", {
    text("path")
    }, [](const auto & args) {
        return Value::fromString(path(args[0].texto).stem().u8string());
    });
add("relativo", "relative", {
    text("from"),
    text("to")
    }, [](const auto & args) {
        const auto source = path(args[0].texto),
        destination = path(args[1].texto); std::error_code error;
        const auto result = fs::relative(destination, source, error); check(error, "relativo",
            destination); return Value::fromString(result.u8string());
    });
module.definirNativo("juntar", [](const auto & args) {
    if (args.empty()) throw std::invalid_argument("fs.juntar exige pelo menos um segmento.");
        fs::path result; for (const auto & arg: args) {
            if (arg.tipo != ValueType::STRING) throw std::invalid_argument("fs.juntar exige segmentos de texto.");
            result /= fs::u8path(arg.texto);
        }
        return Value::fromString(path(result.u8string()).lexically_normal().u8string());
    });
module.definirAliasNativo("join", "juntar");
add("atual", "cwd", {
}, [](const auto &) {
    return Value::fromString(currentDirectory());
});
add("ir", "chdir", {
    text("path")
    }, [](const auto & args) {
        changeDirectory(args[0].texto); return Value::null();
    });
add("home", "home", {
}, [](const auto &) {
    #ifdef _WIN32
    const auto value = std::getenv("USERPROFILE");
    #else
    const auto value = std::getenv("HOME");
    #endif
    if (!value ||! * value) throw std::runtime_error("fs.home: diretorio do usuario indisponivel.");
    return Value::fromString(path(value).u8string());
});
for (bool directory: {
    false,
    true
    }) add(directory?"pastaTemporaria": "temporario", directory?"tempDirectory": "tempFile", {
}, [directory](const auto &) {
    std::random_device random; std::error_code error; const auto root = fs::temp_directory_path(error); check(error,
        

        "temporario", root);
    for (int i = 0; i < 100; ++i) {
        const auto target = path((root /("jls-" + std::to_string(random()) + "-" + std::to_string(random()))).u8string(),
            

            true);
        const bool created = directory?fs::create_directory(target,
            error): FileService::local().create(target.u8string());
        check(error, "temporario",
            target); if (created) return Value::fromString(target.u8string());
    }
    throw std::runtime_error("fs.temporario: nao foi possivel criar caminho exclusivo.");
});
}
