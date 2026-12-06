#include "runtime/files/file_core_module.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/object.hpp"
#include "runtime/core/list.hpp"
#include "runtime/time/civil_time.hpp"
#include "runtime/text/string_internal.hpp"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace jls::files
{
    namespace
    {
        enum class Operation
        {
#define JLS_FILE(operation, pt, en, params, returns, capability, doc) operation,
#include "runtime/files/file_methods.def"
#undef JLS_FILE
        };
        struct Method
        {
            Operation operation;
            const char *pt, *en, *parameters, *returns, *capability, *documentation;
        };
        const Method methods[] = {
#define JLS_FILE(operation, pt, en, params, returns, capability, doc) {Operation::operation, pt, en, params, returns, capability, doc},
#include "runtime/files/file_methods.def"
#undef JLS_FILE
        };
        Value number(std::uintmax_t value)
        {
            if (value > 9007199254740991ULL)
                error("FileSizeError", "Valor excede a precisao inteira do runtime.");
            return Value::fromNumber(static_cast<double>(value));
        }
        void field(Object &object, const std::string &pt, const std::string &en, const Value &value)
        {
            object.definir(pt, value);
            if (pt != en)
                object.definir(en, value);
        }
        Value date(const std::optional<std::int64_t> &value)
        {
            return value ? jls::time::civilDate(*value, false, true) : Value::null();
        }
        Value permissions(const Metadata &info)
        {
            auto result = std::make_shared<Object>();
            field(*result, "leitura", "read", Value::fromBoolean(info.readable));
            field(*result, "escrita", "write", Value::fromBoolean(info.writable));
            field(*result, "execucao", "execute", Value::fromBoolean(info.executable));
            return Value::fromOwnedObject(std::move(result));
        }
        const std::string &text(const std::vector<Value> &arguments, std::size_t index)
        {
            const auto &value = arguments.at(index);
            if (value.tipo != ValueType::STRING)
                error("FileTypeError", "Argumento deve ser String.");
            return value.texto;
        }
        Value list(std::vector<Value> values)
        {
            if (values.size() > FileService::listLimit)
                error("FileSizeError", "Resultado excede 65536 itens.");
            auto result = std::make_shared<List>();
            result->valores = std::move(values);
            return Value::fromOwnedLista(std::move(result));
        }
        std::string bytes(const Value &value)
        {
            if (value.tipo != ValueType::LISTA || !value.lista)
                error("FileTypeError", "bytes deve ser List de inteiros 0..255.");
            if (value.lista->valores.size() > FileService::listLimit)
                error("FileSizeError", "Lista binaria excede 65536 itens.");
            std::string result;
            result.reserve(value.lista->valores.size());
            for (const auto &item : value.lista->valores)
            {
                if (item.tipo != ValueType::NUMBER || !std::isfinite(item.numero) || std::floor(item.numero) != item.numero || item.numero < 0 || item.numero > 255)
                    error("FileTypeError", "Cada byte deve ser inteiro entre 0 e 255, sem conversao implicita.");
                result.push_back(static_cast<char>(static_cast<unsigned char>(item.numero)));
            }
            return result;
        }
        std::string lines(const Value &value)
        {
            if (value.tipo != ValueType::LISTA || !value.lista)
                error("FileTypeError", "lines/linhas deve ser List de String.");
            if (value.lista->valores.size() > FileService::listLimit)
                error("FileSizeError", "Lista de linhas excede 65536 itens.");
            std::string result;
            for (const auto &item : value.lista->valores)
            {
                if (item.tipo != ValueType::STRING)
                    error("FileTypeError", "Cada linha deve ser String.");
                NativeText::validate(item.texto);
                NativeText::append(result, item.texto);
                NativeText::append(result, "\n");
            }
            return result;
        }
        Value call(Operation operation, const std::vector<Value> &args)
        {
            const auto service = FileService::local();
            const auto &path = text(args, 0);
            const auto boolean = [](bool value)
            { return Value::fromBoolean(value); };
            switch (operation)
            {
            case Operation::exists:
                return boolean(service.exists(path));
            case Operation::create:
            case Operation::createIfMissing:
                return boolean(service.create(path));
            case Operation::read:
            case Operation::readText:
                return Value::fromString(service.readText(path));
            case Operation::readBytes:
            {
                const auto raw = service.readRaw(path, std::min(FileService::readLimit(), FileService::listLimit), "file.readBytes");
                std::vector<Value> result;
                result.reserve(raw.size());
                for (const unsigned char byte : raw)
                    result.push_back(Value::fromNumber(byte));
                return list(std::move(result));
            }
            case Operation::readLines:
            {
                const auto contents = service.readText(path);
                std::vector<Value> result;
                std::size_t start = 0;
                for (std::size_t i = 0; i < contents.size(); ++i)
                    if (contents[i] == '\r' || contents[i] == '\n')
                    {
                        if (result.size() == FileService::listLimit)
                            error("FileSizeError", "Arquivo excede 65536 linhas.");
                        result.push_back(Value::fromString(contents.substr(start, i - start)));
                        if (contents[i] == '\r' && i + 1 < contents.size() && contents[i + 1] == '\n')
                            ++i;
                        start = i + 1;
                    }
                if (start < contents.size())
                    result.push_back(Value::fromString(contents.substr(start)));
                return list(std::move(result));
            }
            case Operation::write:
            case Operation::append:
            {
                const auto &contents = text(args, 1);
                NativeText::validate(contents);
                return boolean(service.write(path, contents, operation == Operation::append));
            }
            case Operation::writeBytes:
                return boolean(service.write(path, bytes(args[1])));
            case Operation::writeLines:
                return boolean(service.write(path, lines(args[1])));
            case Operation::appendLine:
            {
                std::string contents = text(args, 1);
                NativeText::validate(contents);
                if (contents.empty() || (contents.back() != '\n' && contents.back() != '\r'))
                    NativeText::append(contents, "\n");
                return boolean(service.write(path, contents, true));
            }
            case Operation::clear:
                service.regular(service.path(path, true), "clear");
                return boolean(service.write(path, ""));
            case Operation::remove:
                return boolean(service.remove(path));
            case Operation::copy:
            case Operation::copyIfExists:
                return boolean(service.copy(path, text(args, 1), operation == Operation::copyIfExists));
            case Operation::move:
                return boolean(service.move(path, text(args, 1)));
            case Operation::rename:
                return boolean(service.rename(path, text(args, 1)));
            case Operation::size:
            case Operation::empty:
            {
                service.regular(service.path(path), "size");
                const auto value = service.info(path).size;
                return operation == Operation::empty ? boolean(value == 0) : number(value);
            }
            case Operation::extension:
                return Value::fromString(service.path(path).extension().u8string());
            case Operation::name:
                return Value::fromString(service.path(path).filename().u8string());
            case Operation::stem:
                return Value::fromString(service.path(path).stem().u8string());
            case Operation::directory:
                return Value::fromString(service.path(path).parent_path().u8string());
            case Operation::absolute:
            {
                std::error_code code;
                const auto absolute = std::filesystem::absolute(service.path(path), code);
                if (code)
                    fail(code, "absolute", service.path(path));
                return Value::fromString(absolute.lexically_normal().u8string());
            }
            case Operation::relative:
            {
                std::error_code code;
                const auto target = std::filesystem::absolute(service.path(path), code);
                if (code)
                    fail(code, "relative", service.path(path));
                const auto base = std::filesystem::absolute(service.path(text(args, 1)), code);
                if (code)
                    fail(code, "relative", service.path(text(args, 1)));
                const auto relative = target.lexically_normal().lexically_relative(base.lexically_normal());
                if (relative.empty())
                    error("FilePathError", "Os caminhos possuem raizes/volumes incompativeis.", "relative");
                return Value::fromString(relative.generic_u8string());
            }
            case Operation::modifiedAt:
            case Operation::createdAt:
            case Operation::accessedAt:
            {
                const auto info = service.info(path);
                if (!info.exists)
                    error("FileNotFoundError", "Arquivo nao encontrado.", "time", info.path);
                return date(operation == Operation::modifiedAt ? info.modified : operation == Operation::createdAt ? info.created
                                                                                                                   : info.accessed);
            }
            case Operation::info:
                return metadataValue(service.info(path));
            case Operation::type:
                return Value::fromString(service.info(path).type);
            case Operation::permissions:
                return permissions(service.info(path));
            case Operation::readable:
                return boolean(service.info(path).readable);
            case Operation::writable:
                return boolean(service.info(path).writable);
            case Operation::hidden:
                return boolean(service.info(path).hidden);
            case Operation::compare:
                return Value::fromNumber(service.compare(path, text(args, 1)));
            case Operation::equals:
            {
                const auto left = service.info(path), right = service.info(text(args, 1));
                service.regular(left.path, "equals");
                service.regular(right.path, "equals");
                return boolean(left.size == right.size && service.compare(path, text(args, 1)) == 0);
            }
            case Operation::findText:
            {
                std::vector<Value> result;
                for (const auto &at : service.findText(path, text(args, 1)))
                {
                    auto position = std::make_shared<Object>();
                    field(*position, "linha", "line", number(at.line));
                    field(*position, "coluna", "column", number(at.column));
                    result.push_back(Value::fromOwnedObject(std::move(position)));
                }
                return list(std::move(result));
            }
            case Operation::replaceText:
                return number(service.replaceText(path, text(args, 1), text(args, 2)));
            case Operation::countLines:
            case Operation::countWords:
            case Operation::countCharacters:
            {
                std::size_t count = 0;
                bool previousSpace = true, previousCR = false, any = false, lastBreak = false;
                service.scanText(path, [&](char32_t cp)
                                 {
            any=true;
            if(operation==Operation::countCharacters)++count;
            else if(operation==Operation::countWords) {
                const bool space=NativeText::property(cp,NativeText::Property::Space);
                if(!space&&previousSpace)++count;
                previousSpace=space;
            } else {
                if(cp=='\r'||(cp=='\n'&&!previousCR))++count;
                previousCR=cp=='\r';lastBreak=cp=='\r'||cp=='\n';
            }
            return true; });
                if (operation == Operation::countLines && any && !lastBreak)
                    ++count;
                return number(count);
            }
            case Operation::encoding:
                return Value::fromString(service.encoding(path));
            case Operation::isText:
            case Operation::isBinary:
            {
                const bool binary = service.encoding(path) == "unknown/binary";
                return boolean(operation == Operation::isBinary ? binary : !binary);
            }
            case Operation::hasExtension:
            {
                auto extension = service.path(path).extension().u8string(), expected = text(args, 1);
                if (!expected.empty() && expected.front() != '.')
                    expected.insert(expected.begin(), '.');
                const auto lower = [](std::string &value)
                {for(char& c:value)if(c>='A'&&c<='Z')c=static_cast<char>(c+32); };
                lower(extension);
                lower(expected);
                return boolean(extension == expected);
            }
            case Operation::contains:
                return boolean(!service.findText(path, text(args, 1), true).empty());
            }
            error("FileOperationError", "Operacao de arquivo nao registrada.");
        }
    }

    Value metadataValue(const Metadata &info)
    {
        auto result = std::make_shared<Object>();
        field(*result, "nome", "name", Value::fromString(info.path.filename().u8string()));
        field(*result, "caminho", "path", Value::fromString(info.path.u8string()));
        field(*result, "tamanho", "size", number(info.size));
        field(*result, "tipo", "type", Value::fromString(info.type));
          field(*result, "eArquivo", "isFile", Value::fromBoolean(info.type=="file"));
          field(*result, "ePasta", "isDirectory", Value::fromBoolean(info.type=="directory"));
        field(*result, "extensao", "extension", Value::fromString(info.path.extension().u8string()));
        field(*result, "pasta", "folder", Value::fromString(info.path.parent_path().u8string()));
        field(*result, "existe", "exists", Value::fromBoolean(info.exists));
        field(*result, "legivel", "readable", Value::fromBoolean(info.readable));
        field(*result, "gravavel", "writable", Value::fromBoolean(info.writable));
        field(*result, "oculto", "hidden", Value::fromBoolean(info.hidden));
        field(*result, "permissoes", "permissions", permissions(info));
        field(*result, "modificadoEm", "modifiedAt", date(info.modified));
        field(*result, "criadoEm", "createdAt", date(info.created));
        field(*result, "acessadoEm", "accessedAt", date(info.accessed));
        return Value::fromOwnedObject(std::move(result));
    }
    void registerMethods(Module &module, bool preserveExisting)
    {
        for (const auto &method : methods)
        {
            if (preserveExisting && (module.existeNativo(method.pt) || module.existeNativo(method.en)))
            {
                if (!module.existeNativo(method.pt))
                    module.definirAliasNativo(method.pt, method.en);
                if (!module.existeNativo(method.en))
                    module.definirAliasNativo(method.en, method.pt);
                continue;
            }
            FunctionSpec spec;
            spec.name = method.pt;
            if (spec.name != method.en)
                spec.aliases = {method.en};
            spec.documentation = method.documentation;
            std::istringstream parameters(method.parameters);
            std::string parameter;
            while (std::getline(parameters, parameter, ','))
            {
                const bool isList = parameter == "bytes" || parameter == "lines";
                ParameterSpec item(parameter, {isList ? ValueType::LISTA : ValueType::STRING});
                for (const auto &alias : std::vector<std::pair<std::string, std::string>>{
                         {"path", "caminho"}, {"source", "origem"}, {"destination", "destino"}, {"content", "conteudo"}, {"bytes", "dados"}, {"lines", "linhas"}, {"text", "texto"}, {"name", "novoNome"}, {"oldValue", "antigo"}, {"newValue", "novo"}, {"left", "a"}, {"right", "b"}, {"extension", "extensao"}})
                    if (parameter == alias.first)
                        item.aliases.push_back(alias.second);
                spec.parameters.push_back(std::move(item));
            }
            const std::string returns = method.returns;
            if (returns.rfind("list", 0) == 0)
                spec.returns.types = {ValueType::LISTA};
            else if (returns == "string")
                spec.returns.types = {ValueType::STRING};
            else if (returns == "number")
                spec.returns.types = {ValueType::NUMBER};
            else if (returns == "boolean")
                spec.returns.types = {ValueType::BOOLEAN};
            else if (returns.find("|null") != std::string::npos)
                spec.returns.types = {ValueType::OBJECT, ValueType::NULL_VALUE};
            else
                spec.returns.types = {ValueType::OBJECT};
            module.definirNativo(std::move(spec), [operation = method.operation](const std::vector<Value> &args)
                                 {
                try {return call(operation,args);}
                catch(const JLRuntimeError& failure) {
                    const std::string message=failure.what();
                    if(message.rfind("StringSizeError:",0)==0)error("FileSizeError",message);
                    if(message.rfind("StringEncodingError:",0)==0)error("FileEncodingError",message);
                    throw;
                }
            });
        }
    }
}
Module *FileCoreModule::criar()
{
    auto *module = new Module("arquivo");
    jls::files::registerMethods(*module);
    return module;
}
