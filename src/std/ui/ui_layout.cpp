#include "std/ui/ui_layout.hpp"
#include "std/ui/ui_schema.hpp"
#include "std/ui/ui_defaults.hpp"
#include <algorithm>
#include <cmath>
#include <sstream>
#include <stdexcept>

namespace {
    const Value * prop(const std::shared_ptr < StyleObject > & style, const std::string & name) {
        if (!style)
        return nullptr;
        const auto found = style->properties().find(name);
        return found == style->properties().end()?nullptr: & found->second;
    }
    bool flag(const UIElement & e, const char * name) {
        const auto it = e.attributes.find(name);
        return it != e.attributes.end() && it->second.tipo == ValueType::BOOLEAN && it->second.booleano;
    }
    bool absent(const UIElement & e, const std::shared_ptr < StyleObject > & style) {
        const auto type = e.attributes.find("type");
        const auto display = prop(style, "layout");
        return flag(e, "hidden") ||(type != e.attributes.end() && type->second.texto == "hidden") ||
        (display &&(display->texto == "none" || display->texto == "nenhum")) ||
        (e.elementType == "dialog" &&!flag(e, "open")) ||
        UIElements::require(e.elementType).renderer == UIElements::Renderer::Metadata;
    }
    bool automatic(const Value * value) {
        return!value ||(value->tipo == ValueType::STRING && value->texto == "auto");
    }
    std::string displayMode(const std::shared_ptr < StyleObject > & style,
        const std::string & type) {
        if (const auto * value = prop(style, "layout")) {
            if (value->texto == "inlineBlock" || value->texto == "inline-block")
            return "inline-block";
            if (value->texto == "inlineFlex" || value->texto == "inline-flex")
            return "inline-flex";
            return value->texto;
        }
        return UIDefaultStyles::isInline(type)?"inline": "block";
    }
    bool inlineFlow(const std::string & display) {
        return display == "inline" || display == "inline-block" || display == "inline-flex";
    }
    int gridColumns(const std::shared_ptr < StyleObject > & style) {
        const auto * columns = prop(style, "colunas");
        if (!columns)
        return 1;
        if (columns->tipo == ValueType::NUMBER)
        return std::clamp(static_cast < int >(std::lround(columns->numero)), 1, 12);
        if (columns->tipo != ValueType::STRING)
        return 1;
        const auto repeat = columns->texto.find("repeat(");
        if (repeat != std::string::npos) {
            const auto start = repeat + 7;
            const auto end = columns->texto.find(',', start);
            if (end != std::string::npos)
            try {
                return std::clamp(std::stoi(columns->texto.substr(start, end - start)), 1, 12);
            }
            catch (...) {
                return 1;
            }
        }
        std::istringstream tokens(columns->texto);
        int count = 0;
        std::string token;
        while (tokens >> token)
        ++count;
        return std::clamp(count, 1, 12);
    }
    void move(UILayout::Node & node, int dx, int dy) {
        node.box.border.x += dx;
        node.box.border.y += dy;
        node.box.content.x += dx;
        node.box.content.y += dy;
        for (auto & child: node.children)
        move(child, dx, dy);
    }
}
double UILayout::length(const Value & value, double basis, const Viewport & viewport,
    double fontSize, const std::string & name) {
    if (value.tipo == ValueType::NUMBER)
    return value.numero;
    if (value.tipo == ValueType::STRING) {
        try {
            size_t used = 0;
            const double amount = std::stod(value.texto, & used);
            StyleUnit unit;
            if (styleUnit(value.texto.substr(used), unit))
            return length(Value::fromStyleLength(amount, unit), basis, viewport, fontSize, name);
        }
        catch (const std::invalid_argument &) {
    }
    catch (const std::out_of_range &) {
}
}
if (value.tipo == ValueType::STYLE_LENGTH) {
    const auto amount = value.comprimento.value;
    switch (value.comprimento.unit) {
        case StyleUnit::PX:
        return amount;
        case StyleUnit::PERCENT:
        return basis * amount / 100;
        case StyleUnit::VW:
        case StyleUnit::SVW:
        case StyleUnit::LVW:
        case StyleUnit::DVW:
        return viewport.width * amount / 100;
        case StyleUnit::VH:
        case StyleUnit::SVH:
        case StyleUnit::LVH:
        case StyleUnit::DVH:
        return viewport.height * amount / 100;
        case StyleUnit::REM:
        return 16 * amount;
        case StyleUnit::EM:
        return fontSize * amount;
        case StyleUnit::PT:
        return amount * 96 / 72;
        case StyleUnit::VMIN:
        return std::min(viewport.width, viewport.height) * amount / 100;
        case StyleUnit::VMAX:
        return std::max(viewport.width, viewport.height) * amount / 100;
        default:
        throw std::runtime_error("UIStyleError: unidade '" + std::string(styleUnitName(value.comprimento.unit)) + "' nao suportada neste renderer para dimensoes.");
    }
}
throw std::runtime_error("UIStyleError: medida invalida em '" + name + "'.");
}
int UILayout::pixels(const Value & value, double basis, const Viewport & viewport, double fontSize,
    const std::string & name) {
    const double result = length(value, basis, viewport, fontSize, name);
    if (!std::isfinite(result) || result <- 16000 || result > 16000)
    throw std::runtime_error("UIStyleError: '" + name + "' excede o intervalo visual suportado.");
    return static_cast < int >(std::lround(result));
}
UILayout::Node UILayout::measure(const std::shared_ptr < UIElement > & root,
    const Viewport & viewport,
    const ResolveStyle & resolve, const IntrinsicSize & intrinsic, int rootFont, int defaultGap) {
    const auto layout = [&](const auto & self, const std::shared_ptr < UIElement > & element,
        const Rect & parent, int y, const std::string & align)->Node {
        Node node;
        node.element = element;
        const auto style = resolve(* element);
        if (absent(* element, style)) {
            node.visible = false;
            return node;
        }
        int font = rootFont;
        if (const auto * v = prop(style, "tamanhoFonte"))
        font = pixels(* v, rootFont, viewport, rootFont, "tamanhoFonte");
        const auto side = [&](const char * name) {
            const auto * v = prop(style, name);
            return v &&!automatic(v)?pixels(* v, parent.width, viewport, font, name): 0;
        };
        node.box.margin = {
            side("margemTopo"),
            side("margemDireita"),
            side("margemBaixo"),
            side("margemEsquerda")
        };
        node.box.padding = {
            side("paddingTopo"),
            side("paddingDireita"),
            side("paddingBaixo"),
            side("paddingEsquerda")
        };
        node.box.borderWidth = std::max(0, side("bordaLargura"));
        const auto & m = node.box.margin;
        const auto & p = node.box.padding;
        const int border = node.box.borderWidth;
        const bool container = UIElements::require(element->elementType).renderer == UIElements::Renderer::Container;
        const bool body = element->elementType == "body";
        const std::string display = displayMode(style, element->elementType);
        const int availableW = std::max(0, parent.width - m.left - m.right),
        availableH = std::max(0, parent.height - m.top - m.bottom);
        const int insetW = p.left + p.right + border * 2,
        insetH = p.top + p.bottom + border * 2;
        const auto natural = container?std::pair < int,
        int > {
            0,
            0
        }
        : intrinsic(* element, style, font);
        bool contentBox = false;
        if (const auto * box = prop(style, "boxSizing"))
        contentBox = box->texto == "content-box" || box->texto == "caixa-conteudo";
        int width = inlineFlow(display) &&!container?std::min(availableW,
            natural.first + insetW): availableW;
        if (element->elementType == "img")
        width = std::min(availableW, natural.first + insetW);
        const auto * declaredW = prop(style, "largura");
        const auto * declaredH = prop(style, "altura");
        const auto bound = [&](int amount, const char * min, const char * max, int basis,
            int inset) {
            if (const auto * v = prop(style, min))
            if (!automatic(v))
            amount = std::max(amount, pixels(* v, basis, viewport, font,
                min) +(contentBox?inset: 0));
            if (const auto * v = prop(style, max))
            if (!automatic(v))
            amount = std::min(amount, pixels(* v, basis, viewport, font,
                max) +(contentBox?inset: 0));
            return std::max(0, amount);
        };
        if (!automatic(declaredW)) {
            width = pixels(* declaredW, body?availableW: parent.width, viewport, font,
                "largura") +(contentBox?insetW: 0);
            if (const auto * v = prop(style, "maxLargura"))
            if (!automatic(v))
            width = std::min(width, pixels(* v, parent.width, viewport, font,
                "maxLargura") +(contentBox?insetW: 0));
        }
        else
        width = bound(width, "minLargura", "maxLargura", parent.width, insetW);
        width = std::max(0, width);
        int height = container?availableH: natural.second + insetH;
        const bool fixedHeight =!automatic(declaredH);
        if (fixedHeight) {
            height = pixels(* declaredH, body?availableH: parent.height, viewport, font,
                "altura") +(contentBox?insetH: 0);
            if (const auto * v = prop(style, "maxAltura"))
            if (!automatic(v))
            height = std::min(height, pixels(* v, parent.height, viewport, font,
                "maxAltura") +(contentBox?insetH: 0));
        }
        else
        height = bound(height, "minAltura", "maxAltura", parent.height, insetH);
        height = std::max(0, height);
        const int x = parent.x + m.left,
        top = y + m.top;
        node.box.border = {
            x,
            top,
            width,
            height
        };
        node.box.content = {
            x + p.left + border,
            top + p.top + border,
            std::max(0, width - insetW),
            std::max(0, height - insetH)
        };
        int used = 0;
        if (container) {
            const int gap = prop(style, "gap")?pixels(* prop(style, "gap"), parent.width, viewport,
                font, "gap"): defaultGap;
            const auto * direction = prop(style, "direcao");
            const bool flex = display == "flex" || display == "inline-flex";
            const bool grid = display == "grid";
            const bool row = element->elementType == "tr" || element->elementType == "row" ||
            (flex &&(!direction ||(direction->texto != "column" && direction->texto != "coluna" && direction->texto != "vertical"))) ||
            (direction &&(direction->texto == "row" || direction->texto == "linha" || direction->texto == "horizontal"));
            std::vector < std::shared_ptr < UIElement >> children;
            for (const auto & child: element->children)
            if (!(element->elementType == "details" &&!flag(* element,
                "open") && child->elementType != "summary") &&!absent(* child, resolve(* child)))
            children.push_back(child);
            if (row) {
                int x = node.box.content.x;
                int rowHeight = 0;
                for (size_t i = 0; i < children.size(); ++i) {
                    Rect area {
                        x,
                        node.box.content.y,
                        std::max(0, node.box.content.x + node.box.content.width - x),
                        node.box.content.height
                    };
                    const auto * cross = prop(style, "alinhar");
                    auto child = self(self, children[i], area, area.y, cross?cross->texto: "");
                    x = child.box.border.x + child.box.border.width + gap;
                    rowHeight = std::max(rowHeight, child.advance);
                    node.children.push_back(std::move(child));
                }
                used = rowHeight;
            }
            else if (grid) {
                const int columns = gridColumns(style);
                const int cell = std::max(0,
                    (node.box.content.width - gap *(columns - 1)) / columns);
                int rowHeight = 0;
                int rowY = node.box.content.y;
                int column = 0;
                for (const auto & entry: children) {
                    Rect area {
                        node.box.content.x + column *(cell + gap),
                        rowY,
                        cell,
                        node.box.content.height
                    };
                    auto child = self(self, entry, area, rowY, "");
                    rowHeight = std::max(rowHeight, child.advance);
                    node.children.push_back(std::move(child));
                    if (++column == columns) {
                        rowY += rowHeight + gap;
                        used = rowY - node.box.content.y;
                        rowHeight = 0;
                        column = 0;
                    }
                }
                if (column > 0)
                used += rowHeight;
                else if (used > 0)
                used -= gap;
            }
            else {
                int inlineX = 0;
                int inlineHeight = 0;
                bool lineHasItems = false;
                bool hasPrevious = false;
                const auto finishLine = [&]() {
                    if (!lineHasItems)
                    return;
                    used += inlineHeight;
                    inlineX = 0;
                    inlineHeight = 0;
                    lineHasItems = false;
                    hasPrevious = true;
                };
                for (const auto & entry: children) {
                    const std::string childDisplay = displayMode(resolve(* entry),
                        entry->elementType);
                    if (inlineFlow(childDisplay)) {
                        if (!lineHasItems && hasPrevious)
                        used += gap;
                        Rect area = node.box.content;
                        area.x += inlineX;
                        area.width = std::max(0, area.width - inlineX);
                        const auto * cross = prop(style, "alinhar");
                        auto child = self(self, entry, area, node.box.content.y + used,
                            cross?cross->texto: "");
                        const int right = child.box.border.x - node.box.content.x + child.box.border.width;
                        if (lineHasItems && right > node.box.content.width) {
                            finishLine();
                            used += gap;
                            area = node.box.content;
                            child = self(self, entry, area, node.box.content.y + used,
                                cross?cross->texto: "");
                        }
                        inlineX = child.box.border.x - node.box.content.x + child.box.border.width + gap;
                        inlineHeight = std::max(inlineHeight, child.advance);
                        lineHasItems = true;
                        node.children.push_back(std::move(child));
                    }
                    else {
                        finishLine();
                        if (hasPrevious)
                        used += gap;
                        Rect area = node.box.content;
                        const auto * cross = prop(style, "alinhar");
                        auto child = self(self, entry, area, node.box.content.y + used,
                            cross?cross->texto: "");
                        used += child.advance;
                        hasPrevious = child.advance > 0;
                        node.children.push_back(std::move(child));
                    }
                }
                finishLine();
            }
            if (!fixedHeight)
            height = bound(std::max(body?availableH: 0, used + insetH), "minAltura", "maxAltura",
                parent.height, insetH);
        }
        if (const auto * line = prop(style, "alturaLinha"))
        height = std::max(height, pixels(* line, font, viewport, font, "alturaLinha"));
        node.box.border.height = height;
        node.box.content.height = std::max(0, height - insetH);
        node.advance = m.top + height + m.bottom;
        int px = x,
        py = top;
        if (align == "center" || align == "centro")
        px = parent.x +(parent.width - width) / 2;
        else if (align == "end" || align == "fim" || align == "right" || align == "direita")
        px = parent.x + parent.width - width - m.right;
        const auto * pos = prop(style, "posicao");
        if (pos && pos->texto != "static" && pos->texto != "estatica") {
            const bool relative = pos->texto == "relative" || pos->texto == "relativa";
            const bool fixed = pos->texto == "fixed" || pos->texto == "fixa";
            const Rect anchor = fixed?Rect {
                0,
                0,
                viewport.width,
                viewport.height
            }
            : parent;
            if (const auto * v = prop(style, "esquerda"))
            px =(relative?x: anchor.x) + pixels(* v, anchor.width, viewport, font, "esquerda");
            else if (const auto * v = prop(style, "direita"))
            px = relative?x - pixels(* v, anchor.width, viewport, font,
                "direita"): anchor.x + anchor.width - width - pixels(* v, anchor.width, viewport,
                    font, "direita");
            if (const auto * v = prop(style, "topo"))
            py =(relative?top: anchor.y) + pixels(* v, anchor.height, viewport, font, "topo");
            else if (const auto * v = prop(style, "baixo"))
            py = relative?top - pixels(* v, anchor.height, viewport, font,
                "baixo"): anchor.y + anchor.height - height - pixels(* v, anchor.height, viewport,
                    font, "baixo");
            if (!relative)
            node.advance = 0;
        }
        move(node, px - x, py - top);
        if (const auto * scale = prop(style, "escala")) {
            const double w = width * scale->numero,
            h = height * scale->numero;
            if (!std::isfinite(w) ||!std::isfinite(h) || w > 16000 || h > 16000)
            throw std::runtime_error("UIStyleError: escala excede o intervalo visual suportado.");
            node.box.border.x -= static_cast < int >(std::lround(w - width)) / 2;
            node.box.border.y -= static_cast < int >(std::lround(h - height)) / 2;
            node.box.border.width = static_cast < int >(std::lround(w));
            node.box.border.height = static_cast < int >(std::lround(h));
        }
        if (const auto * v = prop(style, "moverX"))
        node.box.border.x += pixels(* v, parent.width, viewport, font, "moverX");
        if (const auto * v = prop(style, "moverY"))
        node.box.border.y += pixels(* v, parent.height, viewport, font, "moverY");
        return node;
    };
    Node result;
    result.element = root;
    result.box.border = result.box.content = {
        0,
        0,
        viewport.width,
        viewport.height
    };
    int y = 0;
    for (const auto & child: root->children) {
        auto node = layout(layout, child, result.box.content, y, "");
        if (node.advance > 0)
        y += node.advance + defaultGap;
        result.children.push_back(std::move(node));
    }
    return result;
}
