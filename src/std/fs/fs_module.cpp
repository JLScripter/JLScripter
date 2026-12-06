#include "std/fs/fs_module.hpp"
#include "runtime/files/file_service.hpp"
#include "runtime/files/file_core_module.hpp"
#include "std/fs/fs_operations.hpp"
#include "std/fs/fs_watcher.hpp"

#include "std/common/module_utils.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/byte_buffer.hpp"

#include <filesystem>
#include <fstream>
#include <system_error>
#include <limits>
#include <array>

namespace fs = std::filesystem;

namespace {
    fs::path caminhoUtf8(const std::string & texto) {
        return jls::files::FileService::local().path(texto);
    }

    [[noreturn]] void falha(const std::string & funcao, const fs::path & caminho,
        const std::error_code & erro) {
        jls::files::fail(erro, "fs." + funcao, caminho);
    }

    Value escreverArquivo(const std::vector < Value > & argumentos, bool adicionar) {
        const std::string function = adicionar?"fs.adicionar": "fs.escrever";
        ModuleUtils::quantidade(argumentos, 2, 2, function);
        return Value::fromBoolean(jls::files::FileService::local().write(
            ModuleUtils::texto(argumentos, 0,
                function), ModuleUtils::serializar(argumentos[1]), adicionar));
    }


}

Value FsModule::readBytes(const std::string & filename, std::size_t maxBytes) {
    const auto data = jls::files::FileService::local().readRaw(filename, std::min(maxBytes,
        jls::files::FileService::readLimit() * 32), "fs.readBytes");
    return Value::fromBytes(std::vector < std::uint8_t >(data.begin(), data.end()));
}

Module * FsModule::criar(CallbackFactory callback, TimeRuntime * time) {
    auto * arquivo = new Module("fs");
    auto * pasta = new Module("fs.folder");

    FunctionSpec read;
    read.name = "ler";
    read.parameters = {
        ParameterSpec("path", {
            ValueType::STRING,
            ValueType::OBJECT
            })
    };
    read.parameters[0].aliases = {
        "caminho"
    };
    read.returns.types = {
        ValueType::STRING
    };
    read.documentation = "Le arquivo: caminho direto ou {path, encoding: utf-8}.";
    arquivo->definirNativo(std::move(read), [](const std::vector < Value > & a) {
        Value path = a[0];
            if (path.tipo == ValueType::OBJECT && path.objeto) {
                FunctionSpec options;
                options.name = "fs.ler";
                ParameterSpec filePath("path", {
                    ValueType::STRING
                    });
                filePath.aliases = {
                    "caminho"
                };
                ParameterSpec encoding("encoding", {
                    ValueType::STRING
                    });
                encoding.aliases = {
                    "codificacao"
                };
                encoding.optional(Value::fromString("utf-8"));
                encoding.allowedValues = {
                    "utf-8",
                    "utf8"
                };
                options.parameters = {
                    filePath,
                    encoding
                };
                CallArguments fields;
                for (const auto & [key, value]: path.objeto->itens()) fields.named.emplace(key,
                    value);
                path = options.bind(fields)[0];
            }
            NativeValidation::parameter(path, ParameterSpec("path", {
                ValueType::STRING
                }), "fs.ler");
            return Value::fromString(jls::files::FileService::local().readRaw(path.texto,
                jls::files::FileService::readLimit()));
        });
    arquivo->definirNativo("escrever", [](const std::vector < Value > & a) {
        return escreverArquivo(a, false);
        });
    arquivo->definirNativo("adicionar", [](const std::vector < Value > & a) {
        return escreverArquivo(a, true);
        });
    FunctionSpec readBytes;
    readBytes.name = "readBytes";
    readBytes.aliases = {
        "lerBytes"
    };
    readBytes.parameters = {
        ParameterSpec("path", {
            ValueType::STRING
            })
    };
    readBytes.parameters[0].aliases = {
        "caminho"
    };
    readBytes.returns.types = {
        ValueType::BYTES
    };
    readBytes.documentation = "Le todos os bytes sem conversao para texto.";
    arquivo->definirNativo(std::move(readBytes), [](const std::vector < Value > & a) {
        return FsModule::readBytes(a[0].texto);
        });
    for (bool append: {
        false,
        true
        }) {
        FunctionSpec spec;
        spec.name = append?"appendBytes": "writeBytes";
        spec.aliases = {
            append?"adicionarBytes": "escreverBytes"
        };
        spec.parameters = {
            ParameterSpec("path", {
                ValueType::STRING
                }),
            ParameterSpec("data", {
                ValueType::BYTES
                })
        };
        spec.parameters[0].aliases = {
            "caminho"
        };
        spec.parameters[1].aliases = {
            "dados"
        };
        spec.returns.types = {
            ValueType::BOOLEAN
        };
        arquivo->definirNativo(std::move(spec), [append](const std::vector < Value > & a) {
            const std::string function = append?"fs.appendBytes": "fs.writeBytes";
                if (!a[1].bytes) throw JLRuntimeError(JLErrorCode::INTERNAL,
                    "Buffer binario invalido.", function);
                const auto & data = a[1].bytes->data();
                return Value::fromBoolean(jls::files::FileService::local().write(a[0].texto,
                    std::string_view(reinterpret_cast < const char * >(data.data()),
                        data.size()), append));
            });
    }
    arquivo->definirNativo("existe", [](const std::vector < Value > & a) {
        ModuleUtils::quantidade(a, 1, 1, "fs.existe");
            const auto target = caminhoUtf8(ModuleUtils::texto(a, 0,
                "fs.existe")); std::error_code error;
            const bool exists = fs::exists(target, error); if (error) falha("existe", target,
                error);
            return Value::fromBoolean(exists);
        });
    FunctionSpec copy;
    copy.name = "copiar";
    copy.parameters = {ParameterSpec("source", {ValueType::STRING}),
                       ParameterSpec("destination", {ValueType::STRING}),
                       ParameterSpec("options", {ValueType::OBJECT})};
    copy.parameters[0].aliases = {"origem"};
    copy.parameters[1].aliases = {"destino"};
    copy.parameters[2].aliases = {"opcoes"};
    copy.parameters[2].optional(Value::fromOwnedObject(std::make_shared<Object>()));
    copy.returns.types = {ValueType::BOOLEAN};
    copy.documentation = "Copia arquivo. Sobrescrever destino exige {sobrescrever: true} / {overwrite: true}.";
    arquivo->definirNativo(std::move(copy), [](const std::vector<Value>& args) {
        FunctionSpec options;
        options.name = "fs.copiar.opcoes";
        ParameterSpec overwrite("overwrite", {ValueType::BOOLEAN});
        overwrite.aliases = {"sobrescrever"};
        overwrite.optional(Value::fromBoolean(false));
        options.parameters = {overwrite};
        CallArguments fields;
        for (const auto& [name, value] : args[2].objeto->itens()) fields.named.emplace(name, value);
        const auto values = options.bind(fields);
        return Value::fromBoolean(jls::files::FileService::local().copy(args[0].texto, args[1].texto, false, values[0].booleano));
    });
    arquivo->definirNativo("mover", [](const std::vector < Value > & a) {
        ModuleUtils::quantidade(a, 2, 2, "fs.mover");
            return Value::fromBoolean(FsOperations::movePath(ModuleUtils::texto(a, 0, "fs.mover"), ModuleUtils::texto(a, 1, "fs.mover")));
        });
    arquivo->definirNativo("excluir", [](const std::vector < Value > & a) {
        ModuleUtils::quantidade(a, 1, 1, "fs.excluir");
            return Value::fromBoolean(jls::files::FileService::local().remove(ModuleUtils::texto(a,
                0, "fs.excluir")));
        });
    arquivo->definirNativo("tamanho", [](const std::vector < Value > & a) {
        ModuleUtils::quantidade(a, 1, 1, "fs.tamanho");
            const auto service = jls::files::FileService::local(); const auto path = ModuleUtils::texto(a,

                0, "fs.tamanho");
            service.regular(service.path(path), "size");
            return Value::fromNumber(static_cast < double >(service.info(path).size));
        });
    arquivo->definirNativo("info", [](const std::vector < Value > & a) {
        ModuleUtils::quantidade(a, 1, 1, "fs.info");
            return jls::files::metadataValue(jls::files::FileService::local().info(ModuleUtils::texto(a,

                0, "fs.info")));
        });

    pasta->definirNativo("criar", [](const std::vector < Value > & a) {
        ModuleUtils::quantidade(a, 1, 1, "fs.pasta.criar");
            const auto target=ModuleUtils::texto(a,0,"fs.pasta.criar");
            const bool made=FsOperations::createDirectory(target);
            return Value::fromBoolean(made || jls::files::FileService::local().info(target).type=="directory");
        });
    pasta->definirNativo("listar", [](const std::vector < Value > & a) {
        ModuleUtils::quantidade(a, 1, 1, "fs.pasta.listar");
            return FsOperations::listNames(ModuleUtils::texto(a,0,"fs.pasta.listar"));
        });
    pasta->definirNativo("excluir", [](const std::vector < Value > & a) {
        ModuleUtils::quantidade(a, 1, 2, "fs.pasta.excluir");
            const fs::path caminho = caminhoUtf8(ModuleUtils::texto(a, 0, "fs.pasta.excluir"));
            return Value::fromNumber(static_cast<double>(FsOperations::removeDirectory(caminho.u8string(), a.size()==2 && FsOperations::recursiveRemoval(a[1]))));
        });
    pasta->definirNativo("existe", [](const std::vector < Value > & a) {
        ModuleUtils::quantidade(a, 1, 1, "fs.pasta.existe");
            std::error_code erro;
            return Value::fromBoolean(fs::is_directory(caminhoUtf8(ModuleUtils::texto(a, 0,
                "fs.pasta.existe")), erro));
        });
    pasta->definirNativo("copiar", [](const std::vector < Value > & a) {
        ModuleUtils::quantidade(a, 2, 2, "fs.pasta.copiar");
            return Value::fromBoolean(FsOperations::copyDirectory(ModuleUtils::texto(a, 0, "fs.pasta.copiar"), ModuleUtils::texto(a, 1, "fs.pasta.copiar")));
        });
    pasta->definirNativo("mover", [](const std::vector < Value > & a) {
        ModuleUtils::quantidade(a, 2, 2, "fs.pasta.mover");
            return Value::fromBoolean(FsOperations::movePath(ModuleUtils::texto(a, 0, "fs.pasta.mover"), ModuleUtils::texto(a, 1, "fs.pasta.mover")));
        });

    for (const auto & [alias, original]: std::vector < std::pair < std::string, std::string >> {
        {
            "read",
            "ler"
            },
            {
                "write",
                "escrever"
            },
            {
                "append",
                "adicionar"
            },
            {
                "exists",
                "existe"
            },
            {
                "copy",
                "copiar"
            },
            {
                "move",
                "mover"
            },
            {
                "delete",
                "excluir"
            },
            {
                "size",
                "tamanho"
            }
        })
    arquivo->definirAliasNativo(alias, original);
    for (const auto & [alias, original]: std::vector < std::pair < std::string, std::string >> {
        {
            "create",
            "criar"
            },
            {
                "list",
                "listar"
            },
            {
                "delete",
                "excluir"
            },
            {
                "exists",
                "existe"
            },
            {
                "copy",
                "copiar"
            },
            {
                "move",
                "mover"
            }
        })
    pasta->definirAliasNativo(alias, original);

    arquivo->definir("pasta", Value::fromModule(pasta));
    arquivo->definir("folder", Value::fromModule(pasta));
    pasta->definirNativo("__call", [](const auto & args) {
        ModuleUtils::quantidade(args, 1, 1, "fs.pasta");
            return Value::fromString(caminhoUtf8(ModuleUtils::texto(args, 0,
                "fs.pasta")).parent_path().u8string());
        });
    FsOperations::registerMethods(* arquivo);
    FunctionSpec observe;
    observe.name = "observar";
    observe.aliases = {
        "watch"
    };
    observe.parameters = {
        ParameterSpec("path", {
            ValueType::STRING
            }),
        ParameterSpec("callback", {
            ValueType::FUNCTION
            }),
        ParameterSpec("options", {
            ValueType::OBJECT
            })
    };
    observe.parameters[2].optional(Value::fromObject(new Object()));
    arquivo->definirNativo(std::move(observe), [callback, time](const auto & args) {
        if (!time ||!callback) throw std::runtime_error("fs.observar: contexto de callbacks indisponivel.");
            FunctionSpec options; options.name = "fs.observar.opcoes"; ParameterSpec recursive("recursivo",
                {
                ValueType::BOOLEAN
                }); recursive.aliases = {
                "recursive"
            }; recursive.optional(Value::fromBoolean(false)); options.parameters = {
                recursive
            }; CallArguments fields;
            for (const auto & field: args[2].objeto->itens()) fields.named.emplace(field);
            return FsWatcher::create(args[0].texto, callback(args[1].funcao), * time,
                options.bind(fields)[0].booleano);
        });
    jls::files::registerMethods(* arquivo, true);
    return arquivo;
}
