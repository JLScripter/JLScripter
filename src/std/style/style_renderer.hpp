#pragma once

#include <string>

class StyleObject;

// Contrato deliberadamente independente de CSS. Cada backend futuro
// (web, desktop ou mobile) traduz o mesmo modelo validado para seu destino.
class StyleRenderer
{
public:
    virtual ~StyleRenderer() = default;
    virtual std::string render(const StyleObject &style) const = 0;
};
