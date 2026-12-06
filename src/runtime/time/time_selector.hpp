#pragma once
#include "runtime/core/native_object.hpp"

namespace jls::time
{
    enum class Field { Hour };
    struct SelectorDefinition { const char *name; Field field; };
    inline constexpr SelectorDefinition selectors[] = {{"hr", Field::Hour}};

    // Immutable first-class native symbol. The parser handles it as any other value.
    class TimeSelector final : public NativeObject
    {
    public:
        const Field field;
        explicit TimeSelector(Field value) : NativeObject("time.selector"), field(value) {}
        std::string representar() const override { return "hr"; }
    };
}
