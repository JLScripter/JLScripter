#include "runtime/core/color_value.hpp"

#include <array>
#include <cctype>
#include <unordered_map>

namespace
{
int nibble(char value)
{
    if (value >= '0' && value <= '9') return value - '0';
    const auto lower = static_cast<char>(std::tolower(static_cast<unsigned char>(value)));
    if (lower >= 'a' && lower <= 'f') return lower - 'a' + 10;
    return -1;
}

std::string lower(std::string value)
{
    for (auto &ch : value) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return value;
}
}

bool ColorValue::parseHex(const std::string &source, ColorValue &result)
{
    if (source.empty() || source.front() != '#') return false;
    const auto length = source.size() - 1;
    if (length != 3 && length != 4 && length != 6 && length != 8) return false;
    std::array<int, 8> digits{};
    for (std::size_t i = 0; i < length; ++i)
    {
        digits[i] = nibble(source[i + 1]);
        if (digits[i] < 0) return false;
    }
    const auto byte = [&](std::size_t index)
    {
        return static_cast<std::uint8_t>(length <= 4 ? digits[index] * 17 : digits[index] * 16 + digits[index + 1]);
    };
    result.red = byte(0);
    result.green = byte(length <= 4 ? 1 : 2);
    result.blue = byte(length <= 4 ? 2 : 4);
    result.alpha = length == 4 ? byte(3) : length == 8 ? byte(6) : 255;
    return true;
}

bool ColorValue::named(const std::string &source, ColorValue &result)
{
    static const std::unordered_map<std::string, ColorValue> names = {
        {"branco", {255, 255, 255, 255}}, {"white", {255, 255, 255, 255}},
        {"preto", {0, 0, 0, 255}}, {"black", {0, 0, 0, 255}},
        {"vermelho", {255, 0, 0, 255}}, {"red", {255, 0, 0, 255}},
        {"verde", {0, 128, 0, 255}}, {"green", {0, 128, 0, 255}},
        {"azul", {0, 0, 255, 255}}, {"blue", {0, 0, 255, 255}},
    };
    const auto found = names.find(lower(source));
    if (found == names.end()) return false;
    result = found->second;
    return true;
}

std::string ColorValue::toHex() const
{
    static constexpr char hex[] = "0123456789abcdef";
    std::string result = "#000000";
    const std::array<std::uint8_t, 4> channels{red, green, blue, alpha};
    for (std::size_t i = 0; i < 3; ++i)
    {
        result[1 + i * 2] = hex[channels[i] >> 4];
        result[2 + i * 2] = hex[channels[i] & 0x0f];
    }
    if (alpha != 255)
    {
        result += "00";
        result[7] = hex[alpha >> 4];
        result[8] = hex[alpha & 0x0f];
    }
    return result;
}
