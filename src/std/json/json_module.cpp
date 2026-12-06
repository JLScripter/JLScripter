#include "std/common/productivity.hpp"
#include "std/json/json_module.hpp"

#include "std/json/json_parser.hpp"
#include "std/json/json_format.hpp"
#include "std/common/module_utils.hpp"
#include "runtime/core/object.hpp"
#include "runtime/collections/collection_methods.hpp"

#include <stdexcept>
#include <cmath>

Module * JsonModule::criar() {
    auto * modulo = new Module("json");

    FunctionSpec parse;
    parse.name = "ler";
    parse.aliases = {
        "read",
        "parse",
        "parsear"
    };
    parse.parameters = {
        ParameterSpec("text", {
            ValueType::STRING
            })
    };
    parse.parameters[0].aliases = {
        "texto"
    };
    parse.documentation = "Converte texto JSON em valor JLScript.";
    modulo->definirNativo(std::move(parse), [](const std::vector < Value > & argumentos) {
        return jsonParsear(argumentos[0].texto);
        });
    FunctionSpec stringify;
    stringify.name = "texto";
    stringify.aliases = {
        "stringificar",
        "stringify",
        "text"
    };
    stringify.parameters = {
        ParameterSpec("value"),
        ParameterSpec("options", {
            ValueType::OBJECT
            })
    };
    stringify.parameters[0].aliases = {
        "valor"
    };
    stringify.parameters[1].aliases = {
        "opcoes"
    };
    stringify.parameters[1].optional(Value::fromObject(new Object()));
    stringify.returns.types = {
        ValueType::STRING
    };
    stringify.documentation = "Serializa um valor JLScript para JSON.";
    modulo->definirNativo(std::move(stringify), [](const std::vector < Value > & argumentos) {
        FunctionSpec options; options.name = "json.texto.opcoes";
            ParameterSpec pretty("formatado", {
                ValueType::BOOLEAN
                }); pretty.aliases = {
                "pretty"
            }; pretty.optional(Value::fromBoolean(false));
            ParameterSpec indent("indentacao", {
                ValueType::NUMBER
                }); indent.aliases = {
                "indent"
            }; indent.minimum = 0; indent.maximum = 8; indent.optional(Value::fromNumber(2));
            ParameterSpec sorted("ordenarChaves", {
                ValueType::BOOLEAN
                }); sorted.aliases = {
                "sortKeys"
            }; sorted.optional(Value::fromBoolean(false));
            options.parameters = {
                pretty,
                indent,
                sorted
            }; CallArguments fields;
            for (const auto & entry: argumentos[1].objeto->itens()) fields.named.emplace(entry);
            const auto config = options.bind(fields);
            if (config[1].numero != std::floor(config[1].numero)) throw std::invalid_argument("json.texto: indentacao deve ser inteira.");
            return Value::fromString(JsonFormat::stringify(argumentos[0], config[0].booleano,
                static_cast < unsigned >(config[1].numero), config[2].booleano));
        });
    for (bool pretty: {
        false,
        true
        }) {
        FunctionSpec spec;
        spec.name = pretty?"formatar": "minificar";
        spec.aliases = {
            pretty?"format": "minify"
        };
        spec.parameters = {
            ParameterSpec("value")
        };
        spec.parameters[0].aliases = {
            "valor"
        };
        spec.returns.types = {
            ValueType::STRING
        };
        modulo->definirNativo(std::move(spec), [pretty](const auto & args) {
            const auto value = args[0].tipo == ValueType::STRING?jsonParsear(args[0].texto): args[0];
                return Value::fromString(JsonFormat::stringify(value, pretty));
            });
    }
    FunctionSpec validation;
    validation.name = "validar";
    validation.aliases = {
        "validation"
    };
    validation.parameters = {
        ParameterSpec("text", {
            ValueType::STRING
            })
    };
    validation.parameters[0].aliases = {
        "texto"
    };
    validation.returns.types = {
        ValueType::OBJECT
    };
    validation.documentation = "Valida JSON e retorna {valido,erro,linha,coluna}. Para Boolean use json.valido/isValid/validate.";
    modulo->definirNativo(std::move(validation), [](const auto & args) {
        auto result = std::make_shared < Object >(); bool valid = true; std::string error; std::size_t line = 0,
        column = 0;
            try {
                jsonParsear(args[0].texto);
            } catch (const JsonParseError & e) {
                valid = false; error = e.what(); line = e.line; column = e.column;
            }
            result->definir("valido", Value::fromBoolean(valid)); result->definir("valid",
                Value::fromBoolean(valid));
            result->definir("erro",
                valid?Value::null(): Value::fromString(error)); result->definir("error",
                valid?Value::null(): Value::fromString(error));
            result->definir("linha", Value::fromNumber(line)); result->definir("line",
                Value::fromNumber(line));
            result->definir("coluna", Value::fromNumber(column)); result->definir("column",
                Value::fromNumber(column));
            return Value::fromOwnedObject(result);
        });
    FunctionSpec valid;
    valid.name = "valido";
    valid.aliases = {
        "isValid",
        "validate"
    };
    valid.parameters = {
        ParameterSpec("text", {
            ValueType::STRING
            })
    };
    valid.returns.types = {
        ValueType::BOOLEAN
    };
    modulo->definirNativo(std::move(valid), [](const auto & args) {
        try {
            jsonParsear(args[0].texto); return Value::fromBoolean(true);
            } catch (const JsonParseError &) {
                return Value::fromBoolean(false);
            }
        });
    for (const auto & entry: std::vector < std::pair < std::string, std::string >> {
        {
            "obter",
            "get"
            },
            {
                "definir",
                "set"
            },
            {
                "remover",
                "remove"
            },
            {
                "tem",
                "has"
            }
        }) {
        FunctionSpec spec;
        spec.name = entry.first;
        spec.aliases = {
            entry.second
        };
        spec.parameters = {
            ParameterSpec("value", {
                ValueType::OBJECT
                }),
            ParameterSpec("path", {
                ValueType::STRING
                })
        };
        spec.parameters[0].aliases = {
            "valor"
        };
        spec.parameters[1].aliases = {
            "caminho"
        };
        if (entry.second == "set") spec.parameters.emplace_back("newValue");
        const auto op = entry.second;
        modulo->definirNativo(std::move(spec), [op](const auto & args) {
            std::vector < Value > path {
                args[1]
                }; if (op == "set") path.push_back(args[2]);
                if (op == "has") {
                    try {
                        Collections::call(args[0], "obterCaminho", path, {
                        }); return Value::fromBoolean(true);
                }
                catch (const std::exception & e) {
                    if (std::string(e.what()).find("ObjectKeyError:") != std::string::npos) return Value::fromBoolean(false);
                    throw;
                }
            }
            return Collections::call(args[0],
                op == "get"?"obterCaminho": op == "set"?"definirCaminho": "removerCaminho", path, {
            });
    });
}
jls::productivity::registerModule(*modulo, "json");
return modulo;
}
