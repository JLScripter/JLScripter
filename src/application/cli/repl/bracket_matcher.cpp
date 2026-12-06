#include "application/cli/repl/bracket_matcher.hpp"
#include <utility>
namespace jls::repl
{
    std::vector<std::size_t> matchingBrackets(const std::string &text, std::size_t cursor)
    {
        std::vector<std::pair<char, std::size_t>> stack;
        char quote = 0;
        std::size_t quoteLength = 1;
        bool escaped = false, lineComment = false, blockComment = false;
        for (std::size_t i = 0; i < text.size(); ++i)
        {
            const char ch = text[i];
            if (lineComment)
            {
                if (ch == '\n')
                    lineComment = false;
                continue;
            }
            if (blockComment)
            {
                if (ch == '*' && i + 1 < text.size() && text[i + 1] == '/')
                {
                    blockComment = false;
                    ++i;
                }
                continue;
            }
            if (quote)
            {
                if (escaped)
                    escaped = false;
                else if (ch == '\\')
                    escaped = true;
                else if (ch == quote && text.compare(i, quoteLength, std::string(quoteLength, quote)) == 0)
                { quote = 0; i += quoteLength - 1; }
                continue;
            }
            if (ch == '\'' || ch == '"' || ch == '`')
            {
                quote = ch;
                quoteLength = ch != '`' && text.compare(i, 3, std::string(3, ch)) == 0 ? 3 : 1;
                i += quoteLength - 1;
                continue;
            }
            if (ch == '/' && i + 1 < text.size())
            {
                if (text[i + 1] == '/')
                {
                    lineComment = true;
                    ++i;
                    continue;
                }
                if (text[i + 1] == '*')
                {
                    blockComment = true;
                    ++i;
                    continue;
                }
            }
            if (ch == '(' || ch == '[' || ch == '{')
                stack.push_back({ch, i});
            else if (ch == ')' || ch == ']' || ch == '}')
            {
                if (stack.empty())
                    continue;
                const auto opening = stack.back();
                stack.pop_back();
                if ((opening.first == '(' && ch != ')') || (opening.first == '[' && ch != ']') || (opening.first == '{' && ch != '}'))
                    continue;
                if (cursor == i || cursor == opening.second || (cursor && (cursor - 1 == i || cursor - 1 == opening.second)))
                    return {opening.second, i};
            }
        }
        return {};
    }
}
