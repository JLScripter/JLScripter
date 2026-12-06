#include "application/cli/repl/syntax_highlight.hpp"
#include "application/cli/theme/theme_manager.hpp"
#include "frontend/lexer/keywords.hpp"
#include <algorithm>
#include <cctype>

namespace jls::repl
{
    std::string highlightSource(const std::string &text, const std::vector<std::string> &builtins,
                                const std::vector<std::string> &commands, const std::vector<std::string> &bindings)
    {
        if (ThemeManager::isNoColor())
            return text;
        std::string result;
        // Validate names using the same command registry and passive session
        // bindings as execution/completion. Never evaluate code for coloring.
        bool lineStart = true;
        for (std::size_t i = 0; i < text.size();)
        {
            const auto start = i;
            const char ch = text[i];
            if (ch == '\n')
            {
                lineStart = true;
                result += ch;
                ++i;
                continue;
            }
            if (ch == ' ' || ch == '\t')
            {
                result += ch;
                ++i;
                continue;
            }
            const bool head = lineStart;
            lineStart = false;
            ColorToken token = ColorToken::Normal;
            if (ch == '!' && i + 1 < text.size() && (text[i + 1] == ' ' || text[i + 1] == '\t'))
            {
                i = text.size();
                token = head ? ColorToken::Command : ColorToken::Muted;
            }
            else if (ch == '\'' || ch == '"' || ch == '`')
            {
                const char quote = ch;
                const std::size_t quoteLength = quote != '`' && text.compare(i,3,std::string(3,quote)) == 0 ? 3 : 1;
                const std::string delimiter(quoteLength,quote);
                i += quoteLength;
                while (i < text.size())
                {
                    if (text[i] == '\\')
                    {
                        i = std::min(i + 2, text.size());
                        continue;
                    }
                    if (text.compare(i,quoteLength,delimiter) == 0)
                    { i += quoteLength; break; }
                    ++i;
                }
                token = ColorToken::String;
            }
            else if (ch == '/' && i + 1 < text.size() && (text[i + 1] == '/' || text[i + 1] == '*'))
            {
                i = text.size();
                token = ColorToken::Muted;
            }
            else if (std::isdigit(static_cast<unsigned char>(ch)))
            {
                ++i;
                while (i < text.size() && (std::isalnum(static_cast<unsigned char>(text[i])) || text[i] == '.' || text[i] == '_'))
                    ++i;
                token = ColorToken::Number;
            }
            else if (ch == '#' || (head && ch == '.') || std::isalpha(static_cast<unsigned char>(ch)) || ch == '_' || static_cast<unsigned char>(ch) >= 128)
            {
                ++i;
                while (i < text.size() && (std::isalnum(static_cast<unsigned char>(text[i])) || text[i] == '_' || static_cast<unsigned char>(text[i]) >= 128))
                    ++i;
                const auto name = text.substr(start, i - start);
                const bool known = std::find(builtins.begin(), builtins.end(), name) != builtins.end();
                const bool command = std::any_of(commands.begin(),commands.end(),[&](const auto &candidate)
                    {return candidate==name || candidate.rfind(name+" ",0)==0;});
                const bool binding = std::find(bindings.begin(),bindings.end(),name)!=bindings.end();
                token = ch == '#' ? ColorToken::Module
                      : known || (head && command) ? ColorToken::Warning
                      : (Keywords::tabela.count(name)||Keywords::contextuais.count(name)) ? ColorToken::Keyword
                      : head && !binding && !commands.empty() ? ColorToken::Error
                      : ColorToken::Identifier;
            }
            else
                ++i;
            result += ThemeManager::aplicar(token, text.substr(start, i - start));
        }
        return result;
    }
}
