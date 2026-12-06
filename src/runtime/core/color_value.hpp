#pragma once

#include <cstdint>
#include <string>

struct ColorValue
{
    std::uint8_t red = 0;
    std::uint8_t green = 0;
    std::uint8_t blue = 0;
    std::uint8_t alpha = 255;

    static bool parseHex(const std::string &source, ColorValue &result);
    static bool named(const std::string &source, ColorValue &result);
    std::string toHex() const;

    bool operator==(const ColorValue &other) const
    {
        return red == other.red && green == other.green && blue == other.blue && alpha == other.alpha;
    }
};
