#include "std/json/json_format.hpp"
#include "std/json/json_parser.hpp"
#include "runtime/core/object.hpp"
#include "runtime/core/list.hpp"
#include "runtime/collections/collection_methods.hpp"
#include <algorithm>
#include <stdexcept>

namespace {
    std::string ordered(const Value & value, unsigned depth) {
        if (depth > 128) throw std::runtime_error("JSON excede 128 niveis.");
        if (value.tipo == ValueType::OBJECT && value.objeto) {
            auto keys = value.objeto->ordem();
            std::sort(keys.begin(), keys.end());
            std::string result = "{";
            for (const auto & key: keys) {
                if (result.size() > 1) result += ',';
                result += jsonStringificar(Value::fromString(key)) + ":" + ordered(value.objeto->obter(key),
                    
                    depth + 1);
            }
            return result + "}";
        }
        if (value.tipo == ValueType::LISTA && value.lista) {
            std::string result = "[";
            for (const auto & child: value.lista->valores) {
                if (result.size() > 1) result += ',';
                result += ordered(child, depth + 1);
            }
            return result + "]";
        }
        return jsonStringificar(value);
    }
}
std::string JsonFormat::stringify(const Value & value, bool pretty, unsigned indent, bool sorted) {
    // The existing serializer validates cycles and non-JSON values first.
    std::string compact = Collections::json(value, true);
    if (sorted) compact = ordered(value, 0);
    if (!pretty) return compact;
    if (indent > 8) throw std::invalid_argument("json.texto: indentacao deve estar entre 0 e 8.");
    std::string result;
    unsigned depth = 0;
    bool string = false,
    escape = false;
    const auto newline = [&] {
        result += '\n';
        result.append(depth * indent, ' ');
    };
    for (std::size_t i = 0; i < compact.size(); ++i) {
        const char c = compact[i];
        if (string) {
            result += c;
            if (escape) escape = false;
            else if (c == '\\') escape = true;
            else if (c == '"') string = false;
            continue;
        }
        if (c == '"') {
            string = true;
            result += c;
        }
        else if (c == '{' || c == '[') {
            result += c;
            ++depth;
            if (i + 1 < compact.size() && compact[i + 1] != '}' && compact[i + 1] != ']') newline();
        }
        else if (c == '}' || c == ']') {
            --depth;
            if (i && compact[i - 1] != '{' && compact[i - 1] != '[') newline();
            result += c;
        }
        else if (c == ',') {
            result += c;
            newline();
        }
        else if (c == ':') result += ": ";
        else result += c;
        if (result.size() > 16 * 1024 * 1024) throw std::runtime_error("JSON formatado excede 16 MiB.");
    }
    return result;
}
