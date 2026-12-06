#pragma once
#include <cstdint>
#include <string_view>

namespace jls::utf8
{
    // Strict scalar decoding, shared with BYTES. Failure never advances the cursor.
    inline bool next(std::string_view text, std::size_t &offset, char32_t &scalar) noexcept
    {
        if (offset >= text.size())
            return false;
        auto i = offset;
        const auto first = static_cast<unsigned char>(text[i++]);
        unsigned remaining = 0;
        std::uint32_t code = first, minimum = 0;
        if (first < 0x80)
        {
        }
        else if (first >= 0xc2 && first <= 0xdf)
        {
            remaining = 1;
            code = first & 0x1f;
            minimum = 0x80;
        }
        else if (first >= 0xe0 && first <= 0xef)
        {
            remaining = 2;
            code = first & 0x0f;
            minimum = 0x800;
        }
        else if (first >= 0xf0 && first <= 0xf4)
        {
            remaining = 3;
            code = first & 7;
            minimum = 0x10000;
        }
        else
            return false;
        if (text.size() - i < remaining)
            return false;
        while (remaining--)
        {
            const auto byte = static_cast<unsigned char>(text[i++]);
            if ((byte & 0xc0) != 0x80)
                return false;
            code = (code << 6) | (byte & 0x3f);
        }
        if (code < minimum || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff))
            return false;
        scalar = static_cast<char32_t>(code);
        offset = i;
        return true;
    }
    inline bool valid(std::string_view text) noexcept
    {
        char32_t scalar;
        for (std::size_t offset = 0; offset < text.size();)
            if (!next(text, offset, scalar))
                return false;
        return true;
    }
}
