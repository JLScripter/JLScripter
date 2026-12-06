#pragma once

#include "application/cli/repl/line_buffer.hpp"
#include <functional>
#include <ostream>
#include <vector>

namespace jls::repl
{
struct LineRenderState
{
    int columns = 80;
    int cursorRow = 0;
    int cursorColumn = 0;
    int rows = 1;
    bool visible = false;
};
struct CompletionDisplay
{
    std::string ghost;
    std::vector<std::string> choices;
    std::size_t selected = 0;
    std::string search;
    std::vector<std::size_t> brackets;
};
class LineRenderer
{
public:
    // The flag identifies the actual start of input, not a fragment after a
    // selected bracket or a wrapped row.
    using Highlighter = std::function<std::string(const std::string&, bool)>;
    LineRenderer(std::ostream& output, bool ansi);
    void erase(int columns = 0);
    void draw(const std::string& prompt, const LineBuffer& buffer, int columns,
              const CompletionDisplay& completion = {}, const Highlighter& highlight = {});
    void finish(const std::string& prompt, const LineBuffer& buffer, int columns, const Highlighter& highlight = {});
    void clear();
    const LineRenderState& state() const { return rendered; }
    static std::string plain(const std::string& value);
    void setRows(int rows) {viewportRows=rows<4?4:rows;}
private:
    std::ostream& out;
    bool ansi;
    LineRenderState rendered;
    int viewportRows = 24;
    std::vector<int> paintedWidths;
    void drawView(const std::string& prompt, const LineBuffer& buffer, int columns,
                  const CompletionDisplay& completion, const Highlighter& highlight);
};
}
