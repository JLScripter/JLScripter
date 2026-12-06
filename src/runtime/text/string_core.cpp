#include "runtime/text/string_internal.hpp"
#include "runtime/text/utf8.hpp"
#include "runtime/text/unicode_data.hpp"
#include <algorithm>
#include <cmath>
#include <iterator>

namespace NativeText
{
    [[noreturn]] void error(const std::string &category, const std::string &message, JLErrorCode code)
    {
        throw JLRuntimeError(code, category + ": " + message, "string");
    }
    void validate(std::string_view value)
    {
        if (value.size() > maxBytes)
            error("StringSizeError", "Texto excede o limite de 8 MiB.", JLErrorCode::ARGUMENT);
        if (!jls::utf8::valid(value))
            error("StringEncodingError", "UTF-8 invalido; nenhum byte foi substituido.");
    }
    const std::string &text(const Value &value)
    {
        if (value.tipo != ValueType::STRING)
            error("StringTypeError", "Era esperado texto, sem conversao implicita.");
        validate(value.texto);
        return value.texto;
    }
    std::u32string decode(std::string_view value)
    {
        if (value.size() > maxBytes)
            error("StringSizeError", "Texto excede 8 MiB.", JLErrorCode::ARGUMENT);
        std::u32string result;
        result.reserve(value.size());
        char32_t cp = 0;
        for (std::size_t i = 0; i < value.size();)
        {
            if (!jls::utf8::next(value, i, cp))
                error("StringEncodingError", "UTF-8 invalido; nenhum byte foi substituido.");
            result.push_back(cp);
        }
        return result;
    }
    void append(std::string &output, std::string_view part)
    {
        if (part.size() > maxBytes - output.size())
            error("StringSizeError", "Resultado excede 8 MiB.", JLErrorCode::ARGUMENT);
        output.append(part.data(), part.size());
    }
    void append(std::string &output, char32_t cp)
    {
        char bytes[4];
        std::size_t size;
        if (cp < 0x80)
        {
            bytes[0] = static_cast<char>(cp);
            size = 1;
        }
        else if (cp < 0x800)
        {
            bytes[0] = static_cast<char>(0xc0 | (cp >> 6));
            bytes[1] = static_cast<char>(0x80 | (cp & 63));
            size = 2;
        }
        else if (cp < 0x10000)
        {
            bytes[0] = static_cast<char>(0xe0 | (cp >> 12));
            bytes[1] = static_cast<char>(0x80 | ((cp >> 6) & 63));
            bytes[2] = static_cast<char>(0x80 | (cp & 63));
            size = 3;
        }
        else
        {
            bytes[0] = static_cast<char>(0xf0 | (cp >> 18));
            bytes[1] = static_cast<char>(0x80 | ((cp >> 12) & 63));
            bytes[2] = static_cast<char>(0x80 | ((cp >> 6) & 63));
            bytes[3] = static_cast<char>(0x80 | (cp & 63));
            size = 4;
        }
        append(output, std::string_view(bytes, size));
    }
    std::string encode(const std::u32string &value)
    {
        std::string result;
        result.reserve(std::min(maxBytes, value.size()));
        for (char32_t cp : value)
            append(result, cp);
        return result;
    }
    std::size_t natural(const Value &value, const std::string &label)
    {
        if (value.tipo != ValueType::NUMBER || !std::isfinite(value.numero) || value.numero < 0 ||
            std::floor(value.numero) != value.numero)
            error("StringValueError", label + " exige inteiro nao negativo.", JLErrorCode::ARGUMENT);
        if (value.numero > static_cast<double>(maxBytes))
            error("StringSizeError", label + " excede o limite de 8388608.", JLErrorCode::ARGUMENT);
        return static_cast<std::size_t>(value.numero);
    }
    namespace
    {
        template <std::size_t N>
        bool member(char32_t cp, const UnicodeData::Range (&ranges)[N])
        {
            auto it = std::lower_bound(std::begin(ranges), std::end(ranges), cp, [](const auto &range, char32_t c)
                                       { return range.last < c; });
            return it != std::end(ranges) && it->first <= cp;
        }
        template <std::size_t N>
        void mapping(std::string &result, char32_t cp, const UnicodeData::Mapping (&map)[N], const char32_t *data)
        {
            auto it = std::lower_bound(std::begin(map), std::end(map), cp, [](const auto &entry, char32_t c)
                                       { return entry.code < c; });
            if (it == std::end(map) || it->code != cp)
                append(result, cp);
            else
                for (unsigned j = 0; j < it->size; ++j)
                    append(result, data[it->offset + j]);
        }
    }
    bool property(char32_t cp, Property which)
    {
        switch (which)
        {
        case Property::Alpha:
            return member(cp, UnicodeData::alphaRanges);
        case Property::Alnum:
            return member(cp, UnicodeData::alnumRanges);
        case Property::Space:
            return member(cp, UnicodeData::spaceRanges);
        case Property::Upper:
            return member(cp, UnicodeData::upperRanges);
        case Property::Lower:
            return member(cp, UnicodeData::lowerRanges);
        case Property::Cased:
            return member(cp, UnicodeData::casedRanges);
        case Property::Ignorable:
            return member(cp, UnicodeData::ignorableRanges);
        }
        return false;
    }
    std::string changeCase(const std::u32string &input, Case mode, bool capitalize, bool title)
    {
        std::string result;
        result.reserve(std::min(maxBytes, input.size()));
        // Forward/backward context is computed once: runs of combining marks must
        // not turn Final_Sigma handling into quadratic scans.
        std::vector<bool> afterCased(input.size());
        bool nextCased = false;
        if (mode == Case::Lower || title)
            for (std::size_t i = input.size(); i-- > 0;)
            {
                afterCased[i] = nextCased;
                if (!property(input[i], Property::Ignorable))
                    nextCased = property(input[i], Property::Cased);
            }
        bool start = true, previousCased = false;
        for (std::size_t i = 0; i < input.size(); ++i)
        {
            const auto cp = input[i];
            auto active = mode;
            if (capitalize && i)
            {
                append(result, cp);
                continue;
            }
            const bool boundary = property(cp, Property::Space) || cp == U'-' || cp == U'\'' || cp == 0x2019;
            if (title)
                active = start ? Case::Title : Case::Lower;
            if (active == Case::Lower && cp == 0x03a3 && previousCased && !afterCased[i])
                append(result, static_cast<char32_t>(0x03c2));
            else
                switch (active)
                {
                case Case::Upper:
                    mapping(result, cp, UnicodeData::upperMap, UnicodeData::upperData);
                    break;
                case Case::Lower:
                    mapping(result, cp, UnicodeData::lowerMap, UnicodeData::lowerData);
                    break;
                case Case::Title:
                    mapping(result, cp, UnicodeData::titleMap, UnicodeData::titleData);
                    break;
                case Case::Fold:
                    mapping(result, cp, UnicodeData::casefoldMap, UnicodeData::casefoldData);
                    break;
                }
            if (!property(cp, Property::Ignorable))
                previousCased = property(cp, Property::Cased);
            if (boundary)
                start = true;
            else if (property(cp, Property::Cased))
                start = false;
        }
        return result;
    }
    void push(std::vector<Value> &output, Value value)
    {
        if (output.size() >= maxListItems)
            error("StringSizeError", "Resultado excede 65536 elementos.", JLErrorCode::ARGUMENT);
        output.push_back(std::move(value));
    }
    Value list(std::vector<Value> values)
    {
        if (values.size() > maxListItems)
            error("StringSizeError", "Resultado excede 65536 elementos.", JLErrorCode::ARGUMENT);
        auto owner = std::make_shared<List>();
        owner->valores = std::move(values);
        return Value::fromOwnedLista(std::move(owner));
    }
    void matches(std::string_view input, std::string_view needle, bool overlap, const std::function<bool(std::size_t)> &visitor)
    {
        if (needle.empty())
            error("StringValueError", "O alvo/delimitador nao pode ser vazio.", JLErrorCode::ARGUMENT);
        std::vector<std::size_t> prefix(needle.size());
        for (std::size_t i = 1, j = 0; i < needle.size(); ++i)
        {
            while (j && needle[i] != needle[j])
                j = prefix[j - 1];
            if (needle[i] == needle[j])
                ++j;
            prefix[i] = j;
        }
        for (std::size_t i = 0, j = 0; i < input.size(); ++i)
        {
            while (j && input[i] != needle[j])
                j = prefix[j - 1];
            if (input[i] == needle[j])
                ++j;
            if (j == needle.size())
            {
                if (!visitor(i + 1 - j))
                    return;
                j = overlap ? prefix[j - 1] : 0;
            }
        }
    }
}
