#include "std/csv/csv_module.hpp"
#include "runtime/core/module.hpp"
#include "runtime/files/file_service.hpp"
#include "runtime/text/utf8.hpp"
#include "std/common/module_utils.hpp"
#include <charconv>
#include <cmath>
#include <functional>
#include <set>

namespace {
    using Files = jls::files::FileService;
    [[noreturn]] void error(const std::string & message,
        const std::string & file = "", std::size_t line = 1,
        std::size_t column = 1) {
        JLRuntimeError result(
            JLErrorCode::SYNTAX, "CsvError: " + message, "csv", {
        }, {
    }, {
}, {
},
"Confira o cabecalho, o separador e a quantidade de campos.");
result.sourceFile = file;
result.sourceLine = static_cast < int >(line);
result.sourceColumn = static_cast < int >(column);
throw result;
}
struct Options {
    char separator = ',';
    bool convert = false,
    protect = false;
    std::size_t records = 100000,
    columnsLimit = 1024;
    std::vector < std::string > columns,
    required;
};
std::vector < std::string > names(const Value & value) {
    if (value.tipo == ValueType::NULL_VALUE)
    return {
};
if (value.tipo != ValueType::LISTA ||!value.lista)
error("colunas e obrigatorias devem ser listas de nomes.");
std::vector < std::string > result;
std::set < std::string > unique;
if (value.lista->valores.size() > 4096)
error("lista de colunas excessiva.");
for (const auto & item: value.lista->valores) {
    if (item.tipo != ValueType::STRING || item.texto.empty() ||
        !unique.insert(item.texto).second)
    error("nome de coluna vazio, duplicado ou invalido.");
    result.push_back(item.texto);
}
return result;
}
Options options(const Value & value) {
    FunctionSpec spec;
    spec.name = "csv.options";
    ParameterSpec separator("separator", {
        ValueType::STRING
        });
    separator.aliases = {
        "separador"
    };
    separator.optional(Value::fromString(","));
    ParameterSpec convert("convertTypes", {
        ValueType::BOOLEAN
        });
    convert.aliases = {
        "converterTipos"
    };
    convert.optional(Value::fromBoolean(false));
    ParameterSpec protect("protectFormulas", {
        ValueType::BOOLEAN
        });
    protect.aliases = {
        "protegerFormulas"
    };
    protect.optional(Value::fromBoolean(false));
    ParameterSpec columns("columns", {
        ValueType::LISTA,
        ValueType::NULL_VALUE
        });
    columns.aliases = {
        "colunas"
    };
    columns.optional(Value {
    });
ParameterSpec required("required", {
    ValueType::LISTA,
    ValueType::NULL_VALUE
    });
required.aliases = {
    "obrigatorias"
};
required.optional(Value {
});
ParameterSpec records("maxRecords", {
    ValueType::NUMBER
    });
records.aliases = {
    "maxRegistros"
};
records.optional(Value::fromNumber(100000));
records.minimum = 0;
records.maximum = 1000000;
ParameterSpec maxColumns("maxColumns", {
    ValueType::NUMBER
    });
maxColumns.aliases = {
    "maxColunas"
};
maxColumns.optional(Value::fromNumber(1024));
maxColumns.minimum = 1;
maxColumns.maximum = 4096;
spec.parameters = {
    separator,
    convert,
    protect,
    columns,
    required,
    records,
    maxColumns
};
CallArguments args;
if (value.tipo != ValueType::NULL_VALUE) {
    if (value.tipo != ValueType::OBJECT ||!value.objeto)
    error("opcoes devem ser objeto.");
    for (const auto & item: value.objeto->itens())
    args.named.emplace(item);
}
const auto values = spec.bind(args);
Options result;
const auto & sep = values[0].texto;
if (sep.size() != 1 || sep[0] == '"' || sep[0] == '\r' || sep[0] == '\n' ||
    sep[0] == '\0' || static_cast < unsigned char >(sep[0]) >= 128)
error("separador deve ser um caractere ASCII distinto de aspas, CR, LF e "
    "NUL.");
result.separator = sep[0];
result.convert = values[1].booleano;
result.protect = values[2].booleano;
result.columns = names(values[3]);
result.required = names(values[4]);
for (std::size_t i = 5; i < 7; ++i)
if (!std::isfinite(values[i].numero) ||
    std::floor(values[i].numero) != values[i].numero)
error("limites devem ser inteiros finitos.");
result.records = static_cast < std::size_t >(values[5].numero);
result.columnsLimit = static_cast < std::size_t >(values[6].numero);
return result;
}
void headers(const std::vector < std::string > & fields, const Options & settings,
    const std::string & file = "") {
    if (fields.empty() || fields.size() > settings.columnsLimit)
    error("quantidade de colunas invalida.", file);
    std::set < std::string > seen;
    for (std::size_t i = 0; i < fields.size(); ++i) {
        const auto & name = fields[i];
        if (name.empty() ||
            name.find_first_not_of(" \t\r\n") == std::string::npos ||
            !seen.insert(name).second)
        error("coluna vazia ou duplicada no cabecalho.", file, 1, i + 1);
    }
    for (const auto & name: settings.columns)
    if (!seen.count(name))
    error("coluna selecionada ausente: " + name, file);
    for (const auto & name: settings.required)
    if (!seen.count(name))
    error("coluna obrigatoria ausente: " + name, file);
}
// Rows are delivered as they are parsed; the public API still returns a bounded
// list.
void parse(const std::string & text, const Options & settings,
    const std::string & file,
    const std::function < void(const std::vector < std::string > &,
        std::size_t) > & row) {
    std::vector < std::string > fields;
    std::string field;
    bool quoted = false,
    closed = false,
    started = false;
    std::size_t line = 1,
    column = 1,
    rowLine = 1;
    auto emitField = [&] {
        if (fields.size() >= settings.columnsLimit)
        error("maxColumns excedido.", file, line, column);
        fields.push_back(std::move(field));
        field.clear();
        closed = false;
    };
    auto emitRow = [&] {
        emitField();
        row(fields, rowLine);
        fields.clear();
        started = false;
        rowLine = line + 1;
    };
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (quoted) {
            if (c == '"' && i + 1 < text.size() && text[i + 1] == '"') {
                field += '"';
                ++i;
                ++column;
            } else if (c == '"') {
                quoted = false;
                closed = true;
            } else
            field += c;
        } else {
            if (closed && c != settings.separator && c != '\r' && c != '\n')
            error("conteudo apos fechamento das aspas.", file, line, column);
            if (c == '"') {
                if (!field.empty())
                error("aspas no meio de campo sem delimitacao.", file, line, column);
                quoted = true;
                started = true;
            } else if (c == settings.separator) {
                emitField();
                started = true;
            } else if (c == '\r' || c == '\n') {
                emitRow();
                if (c == '\r' && i + 1 < text.size() && text[i + 1] == '\n')
                ++i;
            } else {
                field += c;
                started = true;
            }
        }
        if (c == '\n' ||
            (c == '\r' &&(i + 1 == text.size() || text[i + 1] != '\n'))) {
            ++line;
            column = 1;
        } else
        ++column;
    }
    if (quoted)
    error("campo com aspas nao finalizadas.", file, line, column);
    if (started ||!fields.empty())
    emitRow();
}
Value converted(const std::string & field, bool convert) {
    if (!convert)
    return Value::fromString(field);
    if (field == "true")
    return Value::fromBoolean(true);
    if (field == "false")
    return Value::fromBoolean(false);
    if (field == "null")
    return Value {
};
const auto offset =
!field.empty() &&(field[0] == '-' || field[0] == '+')?1U: 0U;
if (field.size() > offset + 1 && field[offset] == '0' &&
    field[offset + 1] >= '0' && field[offset + 1] <= '9')
return Value::fromString(field);
double number = 0;
const auto parsed =
std::from_chars(field.data(), field.data() + field.size(), number);
if (parsed.ec == std::errc {
}
&& parsed.ptr == field.data() + field.size() &&
!field.empty() && std::isfinite(number) &&
std::abs(number) <= 9007199254740991.0)
return Value::fromNumber(number);
return Value::fromString(field);
}
std::string escape(std::string field, const Options & settings) {
    if (!jls::utf8::valid(field) || field.find('\0') != std::string::npos)
    error("campo deve ser UTF-8 valido sem NUL.");
    if (settings.protect) {
        const auto at = field.find_first_not_of(' ');
        if (at != std::string::npos &&
            std::string("=+-@\t\r\n").find(field[at]) != std::string::npos)
        field.insert(field.begin(), '\'');
    }
    if (field.find_first_of(std::string(1, settings.separator) + "\"\r\n") ==
        std::string::npos)
    return field;
    std::string result = "\"";
    for (char c: field) {
        if (c == '"')
        result += '"';
        result += c;
    }
    return result + '"';
}
Value option(const std::vector < Value > & args, std::size_t index) {
    return args.size() > index?args[index]: Value {
};
}
}
// namespace
Module * CsvModule::criar() {
    auto * csv = new Module("csv");
    csv->definirNativo("ler", [](const std::vector < Value > & a) {
        ModuleUtils::quantidade(a, 1, 2, "csv.ler");
            const auto file = ModuleUtils::texto(a, 0, "csv.ler");
            const auto settings = options(option(a, 1));
            const auto text = Files::local().readText(file);
            auto result = std::make_shared < List >();
            std::vector < std::string > columns;
            bool first = true;
            parse(
                text, settings, file,
                [&](const std::vector < std::string > & fields, std::size_t line) {
                    if (first) {
                        headers(fields, settings, file);
                        columns = fields;
                        first = false;
                        return;
                    }
                    if (fields.size() != columns.size())
                    error("quantidade incorreta de campos.", file, line, 1);
                    if (result->valores.size() >= settings.records)
                    error("maxRecords excedido.", file, line, 1);
                    auto object = std::make_shared < Object >();
                    for (const auto & required: settings.required) {
                        const auto i = std::find(columns.begin(), columns.end(), required) -
                        columns.begin();
                        if (fields[static_cast < std::size_t >(i)].empty())
                        error("campo obrigatorio vazio: " + required, file, line,
                            static_cast < std::size_t >(i) + 1);
                    }
                    const auto & selected =
                    settings.columns.empty()?columns: settings.columns;
                    for (const auto & name: selected) {
                        const auto i = std::find(columns.begin(), columns.end(), name) -
                        columns.begin();
                        object->definir(name, converted(fields[static_cast < std::size_t >(i)],
                            settings.convert));
                    }
                    result->adicionar(Value::fromOwnedObject(object));
                });
            return Value::fromOwnedLista(result);
        });
    csv->definirNativo("escrever", [](const std::vector < Value > & a) {
        ModuleUtils::quantidade(a, 2, 3, "csv.escrever");
            const auto file = ModuleUtils::texto(a, 0, "csv.escrever");
            const auto settings = options(option(a, 2));
            if (a[1].tipo != ValueType::LISTA ||!a[1].lista)
            error("escrever exige lista de objetos.");
            const auto & rows = a[1].lista->valores;
            if (rows.size() > settings.records)
            error("maxRecords excedido.");
            if (rows.empty()) {
                Files::local().atomicWrite(file, "");
                return Value::fromNumber(0);
            }
            if (rows[0].tipo != ValueType::OBJECT ||!rows[0].objeto)
            error("escrever exige objetos.");
            const auto columns =
            settings.columns.empty()?rows[0].objeto->ordem(): settings.columns;
            headers(columns, settings);
            std::string output;
            auto append = [&](const std::string & text) {
                if (text.size() > Files::readLimit() - output.size())
                error("saida excede o limite de texto.");
                output += text;
            };
            for (std::size_t i = 0; i < columns.size(); ++i) {
                if (i)
                append(std::string(1, settings.separator));
                append(escape(columns[i], settings));
            }
            append("\n");
            for (const auto & row: rows) {
                if (row.tipo != ValueType::OBJECT ||!row.objeto)
                error("escrever exige objetos.");
                if (settings.columns.empty() &&
                    row.objeto->ordem().size() != columns.size())
                error("colunas adicionais ou ausentes no objeto; use columns para "
                    "selecionar.");
                for (const auto & required: settings.required)
                if (!row.objeto->existe(required) ||
                    row.objeto->obter(required).toString().empty())
                error("campo obrigatorio vazio ou ausente: " + required);
                for (std::size_t i = 0; i < columns.size(); ++i) {
                    if (!row.objeto->existe(columns[i]))
                    error("objeto nao possui a coluna: " + columns[i]);
                    const auto value = row.objeto->obter(columns[i]);
                    if (value.tipo != ValueType::STRING &&
                        value.tipo != ValueType::NUMBER &&
                        value.tipo != ValueType::BOOLEAN &&
                        value.tipo != ValueType::NULL_VALUE)
                    error("campos de exportacao devem ser valores escalares.");
                    if (value.tipo == ValueType::NUMBER &&!std::isfinite(value.numero))
                    error("numero nao finito na exportacao.");
                    if (i)
                    append(std::string(1, settings.separator));
                    append(escape(value.toString(), settings));
                }
                append("\n");
            }
            Files::local().atomicWrite(file, output);
            return Value::fromNumber(static_cast < double >(rows.size()));
        });
    csv->definirAliasNativo("read", "ler");
    csv->definirAliasNativo("write", "escrever");
    return csv;
}
