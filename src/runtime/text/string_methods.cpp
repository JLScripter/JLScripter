#include "runtime/text/string_internal.hpp"
#include <algorithm>
#include <optional>

namespace NativeText
{
    Value call(const Value &receiver, const Collections::Method &method, const std::vector<Value> &args)
    {
        const auto &source = text(receiver);
        std::optional<std::u32string> decoded;
        const auto points = [&]() -> const std::u32string &
        { if(!decoded) decoded=decode(source); return *decoded; };
        const auto string = [](std::string s)
        { return Value::fromString(s); };
        using O = Collections::Operation;
        switch (method.operation)
        {
        case O::STRING_length:
            return Value::fromNumber(static_cast<double>(points().size()));
        case O::STRING_empty:
            return Value::fromBoolean(source.empty());
        case O::STRING_copy:
            return receiver;
        case O::STRING_upper:
            return string(changeCase(points(), Case::Upper));
        case O::STRING_lower:
            return string(changeCase(points(), Case::Lower));
        case O::STRING_capitalize:
            return string(changeCase(points(), Case::Title, true));
        case O::STRING_title:
            return string(changeCase(points(), Case::Title, false, true));
        case O::STRING_reverse:
        {
            auto reversed = points();
            std::reverse(reversed.begin(), reversed.end());
            return string(encode(reversed));
        }
        case O::STRING_trim:
        case O::STRING_trimStart:
        case O::STRING_trimEnd:
        {
            const auto &cp = points();
            std::size_t start = 0, end = cp.size();
            if (method.operation != O::STRING_trimEnd)
                while (start < end && property(cp[start], Property::Space))
                    ++start;
            if (method.operation != O::STRING_trimStart)
                while (end > start && property(cp[end - 1], Property::Space))
                    --end;
            return string(encode(cp.substr(start, end - start)));
        }
        case O::STRING_isAlpha:
        case O::STRING_isAlphanumeric:
        case O::STRING_isWhitespace:
        case O::STRING_isUpper:
        case O::STRING_isLower:
        {
            const auto &cp = points();
            if (cp.empty())
                return Value::fromBoolean(false);
            const auto op = method.operation;
            bool cased = false;
            for (auto value : cp)
            {
                const bool isCased = property(value, Property::Cased);
                cased |= isCased;
                if ((op == O::STRING_isAlpha && !property(value, Property::Alpha)) ||
                    (op == O::STRING_isAlphanumeric && !property(value, Property::Alnum)) ||
                    (op == O::STRING_isWhitespace && !property(value, Property::Space)) ||
                    (isCased && op == O::STRING_isUpper && !property(value, Property::Upper)) ||
                    (isCased && op == O::STRING_isLower && !property(value, Property::Lower)))
                    return Value::fromBoolean(false);
            }
            return Value::fromBoolean((op == O::STRING_isUpper || op == O::STRING_isLower) ? cased : true);
        }
        case O::STRING_equalsIgnoreCase:
            return Value::fromBoolean(changeCase(points(), Case::Fold) == changeCase(decode(text(args[0])), Case::Fold));
        case O::STRING_charAt:
        case O::STRING_charCodeAt:
        {
            const auto &cp = points();
            const auto i = Collections::index(args[0], cp.size(), false, "StringIndexError");
            return method.operation == O::STRING_charAt ? string(encode(std::u32string(1, cp[i]))) : Value::fromNumber(cp[i]);
        }
        case O::STRING_slice:
        case O::STRING_substring:
        {
            const auto &cp = points();
            const auto start = Collections::index(args[0], cp.size(), true, "StringIndexError");
            const auto end = args.size() == 1 ? cp.size() : Collections::index(args[1], cp.size(), true, "StringIndexError");
            if (start > end)
                error("StringIndexError", "Inicio maior que fim.", JLErrorCode::ARGUMENT);
            return string(encode(cp.substr(start, end - start)));
        }
        case O::STRING_repeat:
        {
            const auto times = natural(args[0], "Repeticoes");
            if (source.empty() || !times)
                return string("");
            if (times > maxBytes / source.size())
                error("StringSizeError", "Repeticao excede 8 MiB.", JLErrorCode::ARGUMENT);
            std::string result;
            result.reserve(times * source.size());
            for (std::size_t i = 0; i < times; ++i)
                result += source;
            return string(result);
        }
        case O::STRING_padStart:
        case O::STRING_padEnd:
        {
            const auto target = natural(args[0], "Tamanho");
            const auto padding = decode(text(args[1]));
            if (padding.empty())
                error("StringValueError", "Preenchimento nao pode ser vazio.", JLErrorCode::ARGUMENT);
            const auto length = points().size();
            if (target <= length)
                return receiver;
            std::string fill;
            fill.reserve(target - length);
            for (std::size_t i = 0; i < target - length; ++i)
                append(fill, padding[i % padding.size()]);
            std::string result;
            result.reserve(std::min(maxBytes, fill.size() + source.size()));
            if (method.operation == O::STRING_padStart)
            {
                append(result, fill);
                append(result, source);
            }
            else
            {
                append(result, source);
                append(result, fill);
            }
            return string(result);
        }
        default:
            return advanced(receiver, method, args);
        }
    }
    Value character(const Value &receiver, const Value &index)
    {
        for (const auto &method : Collections::methods())
            if (method.operation == Collections::Operation::STRING_charAt)
                return call(receiver, method, {index});
        error("StringIndexError", "Contrato de caractere ausente.");
    }
}
