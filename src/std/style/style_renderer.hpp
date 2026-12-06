#pragma once

#include <string>
#include <atomic>
#include "runtime/core/value.hpp"

class StyleObject;
class StyleMetadata;

// Contrato deliberadamente independente de CSS. Cada backend futuro
// (web, desktop ou mobile) traduz o mesmo modelo validado para seu destino.
class StyleRenderer
{
public:
    virtual ~StyleRenderer() = default;
    virtual std::string render(const StyleObject &style) const = 0;
};

class TerminalStyleRenderer final : public StyleRenderer
{
public:
    std::string render(const StyleObject &style) const override;
    std::string render(const Value &value) const;
};

// Host applications set this from terminal capabilities and user settings.
// Environment-level NO_COLOR remains authoritative in the renderer itself.
namespace StyleRenderOptions
{
inline std::atomic_bool terminalOutputEnabled{true};
}

inline void setTerminalStyleOutputEnabled(bool enabled)
{
    StyleRenderOptions::terminalOutputEnabled.store(enabled, std::memory_order_relaxed);
}

bool terminalStyleOutputEnabled();

std::string renderStyledValue(const Value &value);
