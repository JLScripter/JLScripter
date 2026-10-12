#pragma once

#include <string>

enum class StyleUnit { PX, PERCENT, VH, VW, REM, EM };

struct StyleLength
{
    double value = 0;
    StyleUnit unit = StyleUnit::PX;
};

inline const char *styleUnitName(StyleUnit unit)
{
    switch (unit)
    {
    case StyleUnit::PX: return "px";
    case StyleUnit::PERCENT: return "%";
    case StyleUnit::VH: return "vh";
    case StyleUnit::VW: return "vw";
    case StyleUnit::REM: return "rem";
    case StyleUnit::EM: return "em";
    }
    return "px";
}
