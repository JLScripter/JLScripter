#pragma once

#include <string>

enum class StyleUnit
{
    PX,
    PERCENT,
    VH,
    VW,
    REM,
    EM,
    PT,
    VMIN,
    VMAX,
    SVW,
    SVH,
    LVW,
    LVH,
    DVW,
    DVH,
    CH,
    EX,
    DEG,
    RAD,
    TURN
};

struct StyleLength
{
    double value = 0;
    StyleUnit unit = StyleUnit::PX;
};

inline const char *styleUnitName(StyleUnit unit)
{
    switch (unit)
    {
    case StyleUnit::PX:
        return "px";
    case StyleUnit::PERCENT:
        return "%";
    case StyleUnit::VH:
        return "vh";
    case StyleUnit::VW:
        return "vw";
    case StyleUnit::REM:
        return "rem";
    case StyleUnit::EM:
        return "em";
    case StyleUnit::PT:
        return "pt";
    case StyleUnit::VMIN:
        return "vmin";
    case StyleUnit::VMAX:
        return "vmax";
    case StyleUnit::SVW:
        return "svw";
    case StyleUnit::SVH:
        return "svh";
    case StyleUnit::LVW:
        return "lvw";
    case StyleUnit::LVH:
        return "lvh";
    case StyleUnit::DVW:
        return "dvw";
    case StyleUnit::DVH:
        return "dvh";
    case StyleUnit::CH:
        return "ch";
    case StyleUnit::EX:
        return "ex";
    case StyleUnit::DEG:
        return "deg";
    case StyleUnit::RAD:
        return "rad";
    case StyleUnit::TURN:
        return "turn";
    }
    return "px";
}

inline bool styleUnit(const std::string &name, StyleUnit &result)
{
    for (int index = 0; index <= static_cast<int>(StyleUnit::TURN); ++index)
        if (name == styleUnitName(static_cast<StyleUnit>(index)))
        {
            result = static_cast<StyleUnit>(index);
            return true;
        }
    return false;
}
inline bool styleAngle(StyleUnit unit) { return unit == StyleUnit::DEG || unit == StyleUnit::RAD || unit == StyleUnit::TURN; }
