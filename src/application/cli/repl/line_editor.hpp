#pragma once

#include "application/cli/repl/line_buffer.hpp"
#include "application/cli/repl/line_renderer.hpp"
#include "application/cli/terminal/terminal_backend.hpp"
#include "application/cli/terminal/terminal_output.hpp"

namespace jls::repl
{
struct CompletionResult
{
    std::size_t start=0, end=0;
    std::vector<std::string> candidates;
    std::vector<std::string> labels = {};
    std::vector<std::string> kinds = {};
    std::vector<std::string> categories = {};
};
struct EditorOptions
{
    bool inlineSuggestions=true, completionMenu=true, followInput=true;
    bool acceptRight=false, executeOnEof=false;
    bool bracketMatching=true;
    std::string initialPaste;
    std::function<bool(bool)> service = {};
    std::function<void()> onClear = {};
};
struct LineReadResult
{
    enum class Kind { Submit, Cancel, Eof, ExecuteBlock, Service } kind=Kind::Submit;
    std::string text;
    bool pasted = false;
};
class ReplLineEditor
{
public:
    using CompletionProvider=std::function<CompletionResult(const std::string&,std::size_t)>;
    ReplLineEditor(terminal::TerminalOutput& output, const std::vector<std::string>& history,
                   CompletionProvider complete, LineRenderer::Highlighter highlight = {},
                   std::shared_ptr<terminal::TerminalInputState> input = {}, terminal::TerminalBackend* backend = nullptr);
    LineReadResult read(const std::string& prompt, const EditorOptions& options = {});
private:
    terminal::TerminalOutput& output;
    const std::vector<std::string>& history;
    CompletionProvider complete;
    LineRenderer::Highlighter highlight;
    std::shared_ptr<terminal::TerminalInputState> input;
    terminal::TerminalBackend* sessionBackend;
};
}
