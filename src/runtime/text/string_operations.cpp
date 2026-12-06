#include "runtime/text/string_internal.hpp"
#include "runtime/text/string_escape.hpp"
#include "runtime/text/utf8.hpp"
#include <charconv>
#include <cmath>
#include <optional>

namespace NativeText
{
    namespace
    {
        using O = Collections::Operation;
        struct Numeric
        {
            bool valid = false, dot = false;
        };
        bool digit(char ch) { return ch >= '0' && ch <= '9'; }
        Numeric numeric(std::string_view value)
        {
            Numeric result;
            std::size_t i = 0, digits = 0;
            if (i < value.size() && (value[i] == '+' || value[i] == '-'))
                ++i;
            while (i < value.size() && digit(value[i]))
            {
                ++i;
                ++digits;
            }
            if (i < value.size() && value[i] == '.')
            {
                result.dot = true;
                ++i;
                while (i < value.size() && digit(value[i]))
                {
                    ++i;
                    ++digits;
                }
            }
            if (!digits)
                return result;
            if (i < value.size() && (value[i] == 'e' || value[i] == 'E'))
            {
                ++i;
                if (i < value.size() && (value[i] == '+' || value[i] == '-'))
                    ++i;
                auto start = i;
                while (i < value.size() && digit(value[i]))
                    ++i;
                if (i == start)
                    return result;
            }
            result.valid = i == value.size();
            return result;
        }
        bool integerSyntax(std::string_view value)
        {
            if (!value.empty() && (value[0] == '+' || value[0] == '-'))
                value.remove_prefix(1);
            if (value.empty())
                return false;
            for (char ch : value)
                if (!digit(ch))
                    return false;
            return true;
        }
        std::optional<std::size_t> first(std::string_view source, std::string_view needle)
        {
            std::optional<std::size_t> result;
            matches(source, needle, true, [&](std::size_t pos)
                    {result=pos;return false; });
            return result;
        }
        std::size_t pointCount(std::string_view source)
        {
            std::size_t count = 0;
            char32_t cp = 0;
            for (std::size_t i = 0; i < source.size();)
            {
                if (!jls::utf8::next(source, i, cp))
                    error("StringEncodingError", "UTF-8 invalido.");
                ++count;
            }
            return count;
        }
        Value words(std::string_view source)
        {
            std::vector<Value> output;
            std::size_t start = std::string_view::npos;
            char32_t cp = 0;
            for (std::size_t i = 0; i < source.size();)
            {
                auto begin = i;
                jls::utf8::next(source, i, cp);
                if (property(cp, Property::Space))
                {
                    if (start != std::string_view::npos)
                        push(output, Value::fromString(std::string(source.substr(start, begin - start))));
                    start = std::string_view::npos;
                }
                else if (start == std::string_view::npos)
                    start = begin;
            }
            if (start != std::string_view::npos)
                push(output, Value::fromString(std::string(source.substr(start))));
            return list(std::move(output));
        }
        std::string render(const Value &value)
        {
            switch (value.tipo)
            {
            case ValueType::STRING:
                return text(value);
            case ValueType::NUMBER:
                if (!std::isfinite(value.numero))
                    error("StringFormatError", "Formatacao exige numeros finitos.");
                break;
            case ValueType::BOOLEAN:
            case ValueType::NULL_VALUE:
            case ValueType::DURATION:
                break;
            case ValueType::COLOR:
                break;
            default:
                error("StringTypeError", "formatar aceita apenas texto, numero, booleano, null ou duracao.");
            }
            return value.toString();
        }
    }
    Value advanced(const Value &receiver, const Collections::Method &method, const std::vector<Value> &args)
    {
        const auto &source = receiver.texto;
        const auto op = method.operation==O::STRING_index?O::STRING_indexOf:method.operation;
        auto string = [](std::string value)
        { return Value::fromString(value); };
        switch (op)
        {
        case O::STRING_contains:
        case O::STRING_startsWith:
        case O::STRING_endsWith:
        case O::STRING_removePrefix:
        case O::STRING_removeSuffix:
        {
            const auto &needle = text(args[0]);
            bool found = false;
            if (op == O::STRING_contains)
                found = needle.empty() || first(source, needle).has_value();
            else if (op == O::STRING_startsWith || op == O::STRING_removePrefix)
                found = source.compare(0, needle.size(), needle) == 0;
            else
                found = source.size() >= needle.size() && source.compare(source.size() - needle.size(), needle.size(), needle) == 0;
            if (op == O::STRING_removePrefix)
                return string(found ? source.substr(needle.size()) : source);
            if (op == O::STRING_removeSuffix)
                return string(found ? source.substr(0, source.size() - needle.size()) : source);
            return Value::fromBoolean(found);
        }
        case O::STRING_indexOf:
        case O::STRING_lastIndexOf:
        case O::STRING_count:
        {
            const auto &needle = text(args[0]);
            if (needle.empty() && op != O::STRING_count)
                return Value::fromNumber(op == O::STRING_indexOf ? 0 : static_cast<double>(pointCount(source)));
            std::optional<std::size_t> last;
            std::size_t count = 0;
            matches(source, needle, op != O::STRING_count, [&](std::size_t position)
                    {last=position;++count;return op!=O::STRING_indexOf; });
            if (op == O::STRING_count)
                return Value::fromNumber(static_cast<double>(count));
            return Value::fromNumber(last ? static_cast<double>(pointCount(std::string_view(source).substr(0, *last))) : -1);
        }
        case O::STRING_replace:
        case O::STRING_replaceAll:
        {
            const auto &needle = text(args[0]);
            const auto &replacement = text(args[1]);
            std::string result;
            result.reserve(source.size());
            std::size_t start = 0;
            matches(source, needle, false, [&](std::size_t position)
                    {
            append(result,std::string_view(source).substr(start,position-start));append(result,replacement);
            start=position+needle.size();return op==O::STRING_replaceAll; });
            append(result, std::string_view(source).substr(start));
            return string(result);
        }
        case O::STRING_words:
            return words(source);
        case O::STRING_split:
        {
            if (args.empty())
                return words(source);
            const auto &separator = text(args[0]);
            std::vector<Value> output;
            if (separator.empty())
            {
                char32_t cp = 0;
                for (std::size_t i = 0; i < source.size();)
                {
                    auto start = i;
                    jls::utf8::next(source, i, cp);
                    push(output, string(source.substr(start, i - start)));
                }
            }
            else
            {
                std::size_t start = 0;
                matches(source, separator, false, [&](std::size_t position)
                        {push(output,string(source.substr(start,position-start)));start=position+separator.size();return true; });
                push(output, string(source.substr(start)));
            }
            return list(std::move(output));
        }
        case O::STRING_lines:
        {
            std::vector<Value> output;
            if (source.empty())
                return list({});
            std::size_t start = 0;
            for (std::size_t i = 0; i < source.size(); ++i)
                if (source[i] == '\r' || source[i] == '\n')
                {
                    push(output, string(source.substr(start, i - start)));
                    if (source[i] == '\r' && i + 1 < source.size() && source[i + 1] == '\n')
                        ++i;
                    start = i + 1;
                }
            push(output, string(source.substr(start)));
            return list(std::move(output));
        }
        case O::STRING_before:
        case O::STRING_after:
        case O::STRING_between:
        {
            const auto &left = text(args[0]);
            if (op == O::STRING_between)
            {
                const auto &right = text(args[1]);
                if (right.empty())
                    error("StringValueError", "Delimitador nao pode ser vazio.", JLErrorCode::ARGUMENT);
                const auto begin = first(source, left);
                if (!begin)
                    return Value::null();
                const auto offset = *begin + left.size();
                const auto rest = std::string_view(source).substr(offset);
                const auto end = first(rest, right);
                return end ? string(std::string(rest.substr(0, *end))) : Value::null();
            }
            const auto position = first(source, left);
            if (!position)
                return receiver;
            return string(op == O::STRING_before ? source.substr(0, *position) : source.substr(*position + left.size()));
        }
        case O::STRING_truncate:
        {
            auto size = natural(args[0], "Tamanho");
            const auto suffix = decode(args.size() == 2 ? text(args[1]) : "...");
            const auto cp = decode(source);
            if (cp.size() <= size)
                return receiver;
            const auto prefix = size > suffix.size() ? size - suffix.size() : 0;
            auto result = encode(cp.substr(0, prefix));
            append(result, encode(suffix.substr(0, size - prefix)));
            return string(result);
        }
        case O::STRING_normalizeSpaces:
        case O::STRING_removeSpaces:
        {
            std::string result;
            result.reserve(source.size());
            bool pending = false;
            char32_t cp = 0;
            for (std::size_t i = 0; i < source.size();)
            {
                jls::utf8::next(source, i, cp);
                if (property(cp, Property::Space))
                {
                    pending = true;
                    continue;
                }
                if (pending && !result.empty() && op == O::STRING_normalizeSpaces)
                    append(result, static_cast<char32_t>(' '));
                pending = false;
                append(result, cp);
            }
            return string(result);
        }
        case O::STRING_isNumeric:
            return Value::fromBoolean(numeric(source).valid);
        case O::STRING_isInteger:
            return Value::fromBoolean(integerSyntax(source));
        case O::STRING_isDecimal:
        {
            const auto syntax = numeric(source);
            return Value::fromBoolean(syntax.valid && syntax.dot);
        }
        case O::STRING_toInt:
        {
            if (!integerSyntax(source))
                error("StringConversionError", "Texto nao representa um inteiro ASCII completo.");
            std::string_view view = source;
            if (view.front() == '+')
                view.remove_prefix(1);
            long long value = 0;
            const auto parsed = std::from_chars(view.data(), view.data() + view.size(), value);
            if (parsed.ec != std::errc{} || parsed.ptr != view.data() + view.size() || value > 9007199254740991LL || value < -9007199254740991LL)
                error("StringConversionError", "Inteiro fora do intervalo exato de Number (+/- 9007199254740991).");
            return Value::fromNumber(static_cast<double>(value));
        }
        case O::STRING_toFloat:
        {
            if (!numeric(source).valid)
                error("StringConversionError", "Texto nao representa um numero ASCII completo.");
            std::string_view view = source;
            if (view.front() == '+')
                view.remove_prefix(1);
            double value = 0;
            const auto parsed = std::from_chars(view.data(), view.data() + view.size(), value, std::chars_format::general);
            if (parsed.ec != std::errc{} || parsed.ptr != view.data() + view.size() || !std::isfinite(value))
                error("StringConversionError", "Numero fora do intervalo finito representavel.");
            return Value::fromNumber(value);
        }
        case O::STRING_toBool:
        {
            const auto value = changeCase(decode(source), Case::Fold);
            if (value == "true" || value == "verdadeiro")
                return Value::fromBoolean(true);
            if (value == "false" || value == "falso")
                return Value::fromBoolean(false);
            error("StringConversionError", "Use true/false ou verdadeiro/falso, sem whitespace.");
        }
        case O::STRING_format:
        {
            std::string result;
            result.reserve(source.size());
            std::size_t used = 0;
            for (std::size_t i = 0; i < source.size();)
            {
                const auto ch = source[i];
                if (ch == '{' && i + 1 < source.size() && source[i + 1] == '{')
                {
                    append(result, std::string_view("{"));
                    i += 2;
                }
                else if (ch == '}' && i + 1 < source.size() && source[i + 1] == '}')
                {
                    append(result, std::string_view("}"));
                    i += 2;
                }
                else if (ch == '{' && i + 1 < source.size() && source[i + 1] == '}')
                {
                    if (used >= args.size())
                        error("StringFormatError", "Argumentos insuficientes para {}.", JLErrorCode::ARGUMENT);
                    append(result, render(args[used++]));
                    i += 2;
                }
                else if (ch == '{')
                {
                    const auto end = source.find('}', i + 1);
                    if (end == std::string::npos)
                        error("StringFormatError", "Chave de abertura sem fechamento.", JLErrorCode::ARGUMENT);
                    append(result, std::string_view(source).substr(i, end - i + 1));
                    i = end + 1;
                }
                else if (ch == '}')
                    error("StringFormatError", "Chave de fechamento sem abertura.", JLErrorCode::ARGUMENT);
                else
                {
                    const auto end = source.find_first_of("{}", i);
                    const auto length = end == std::string::npos ? source.size() - i : end - i;
                    append(result, std::string_view(source).substr(i, length));
                    i += length;
                }
            }
            if (used != args.size())
                error("StringFormatError", "Argumentos extras sem {} correspondente.", JLErrorCode::ARGUMENT);
            return string(result);
        }
        case O::STRING_escape:
        case O::STRING_unescape:
        {
            std::string result;
            result.reserve(source.size());
            for (std::size_t i = 0; i < source.size(); ++i)
            {
                if (op == O::STRING_escape)
                {
                    if (const auto escaped = jls::text::encodeEscape(source[i]))
                        append(result, std::string_view(escaped));
                    else
                        append(result, std::string_view(source).substr(i, 1));
                }
                else if (source[i] == '\\')
                {
                    char value = 0;
                    if (++i == source.size() || !jls::text::decodeEscape(source[i], value))
                        error("StringValueError", "Escape desconhecido ou incompleto.", JLErrorCode::ARGUMENT);
                    append(result, std::string_view(&value, 1));
                }
                else
                    append(result, std::string_view(source).substr(i, 1));
            }
            return string(result);
        }
        case O::STRING_toBytes:
        case O::STRING_codePoints:
        {
            std::vector<Value> output;
            if (op == O::STRING_toBytes)
            {
                if (source.size() > maxListItems)
                    error("StringSizeError", "Lista excede 65536 bytes.", JLErrorCode::ARGUMENT);
                output.reserve(source.size());
                for (unsigned char byte : source)
                    push(output, Value::fromNumber(byte));
            }
            else
            {
                char32_t cp = 0;
                for (std::size_t i = 0; i < source.size();)
                {
                    jls::utf8::next(source, i, cp);
                    push(output, Value::fromNumber(cp));
                }
            }
            return list(std::move(output));
        }
        default:
            error("StringMethodError", "Operacao desconhecida.");
        }
    }
}
