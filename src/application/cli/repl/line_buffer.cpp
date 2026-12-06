#include "application/cli/repl/line_buffer.hpp"

#include "runtime/text/utf8.hpp"
#include <algorithm>
#include <cctype>
#include <cstdint>

namespace jls::repl
{
    namespace
    {
        std::uint32_t codepoint(const std::string &text, std::size_t &offset)
        {
            if (offset >= text.size()) return 0;
            char32_t value;
            if (jls::utf8::next(text, offset, value)) return static_cast<std::uint32_t>(value);
            ++offset; return 0xfffd;
        }

        bool combining(std::uint32_t cp)
        {
            return (cp >= 0x300 && cp <= 0x36F) || (cp >= 0x1AB0 && cp <= 0x1AFF) ||
                   (cp >= 0x1DC0 && cp <= 0x1DFF) || (cp >= 0x20D0 && cp <= 0x20FF) ||
                   (cp >= 0xFE00 && cp <= 0xFE0F) || (cp >= 0xFE20 && cp <= 0xFE2F) ||
                   (cp >= 0x1F3FB && cp <= 0x1F3FF) || (cp >= 0xE0100 && cp <= 0xE01EF);
        }
        bool word(char value) { return std::isalnum(static_cast<unsigned char>(value)) || value == '_' || static_cast<unsigned char>(value) >= 0x80; }
    }

    std::size_t unicode::next(const std::string &text, std::size_t offset)
    {
        if (offset >= text.size())
            return text.size();
        const auto first = codepoint(text, offset);
        bool regional = first >= 0x1F1E6 && first <= 0x1F1FF;
        bool joined = false;
        while (offset < text.size())
        {
            auto following = offset;
            const auto cp = codepoint(text, following);
            if (combining(cp) || cp == 0x200D || joined || (regional && cp >= 0x1F1E6 && cp <= 0x1F1FF))
            {
                offset = following;
                joined = cp == 0x200D;
                regional = false;
            }
            else
                break;
        }
        return offset;
    }
    std::size_t unicode::previous(const std::string &text, std::size_t offset)
    {
        std::size_t last = 0;
        for (std::size_t i = 0; i < std::min(offset, text.size());)
        {
            last = i;
            const auto following = next(text, i);
            if (following >= offset)
                return last;
            i = following;
        }
        return last;
    }
    int unicode::width(const std::string &text)
    {
        int result = 0;
        for (std::size_t i = 0; i < text.size();)
        {
            const auto end = next(text, i);
            auto scan = i;
            const auto cp = codepoint(text, scan);
            int cell = combining(cp) || cp == 0x200D || cp < 32 || (cp >= 0x7F && cp < 0xA0) ? 0 : 1;
            if (cp >= 0x1100 && (cp <= 0x115F || cp == 0x2329 || cp == 0x232A ||
                                 (cp >= 0x2E80 && cp <= 0xA4CF) || (cp >= 0xAC00 && cp <= 0xD7A3) ||
                                 (cp >= 0xF900 && cp <= 0xFAFF) || (cp >= 0xFE10 && cp <= 0xFE6F) ||
                                 (cp >= 0xFF00 && cp <= 0xFF60) || (cp >= 0xFFE0 && cp <= 0xFFE6) ||
                                 (cp >= 0x1F1E6 && cp <= 0x1FAFF) || cp >= 0x20000))
                cell = 2;
            if (text.substr(i, end - i).find("\xEF\xB8\x8F") != std::string::npos)
                cell = 2;
            result += cell;
            i = end;
        }
        return result;
    }
    std::string unicode::sanitize(const std::string &text, bool multiline)
    {
        std::string result;
        for (std::size_t i = 0; i < text.size();)
        {
            const auto start = i;
            const auto cp = codepoint(text, i);
            if (cp == '\r')
            {
                if (multiline && (i >= text.size() || text[i] != '\n'))
                    result += '\n';
            }
            else if (cp == '\n' && multiline)
                result += '\n';
            else if (cp == '\t' && multiline)
                result += "    ";
            else if (cp >= 32 && !(cp >= 0x7F && cp < 0xA0) && cp != 0x2028 && cp != 0x2029)
                result += cp == 0xFFFD ? "\xEF\xBF\xBD" : text.substr(start, i - start);
        }
        return result;
    }
    bool LineBuffer::set(std::string text)
    {
        if (text.size() > maximumBytes)
            return false;
        value = std::move(text);
        position = value.size();
        return true;
    }
    bool LineBuffer::insert(const std::string &text) { return replace(position, position, text); }
    bool LineBuffer::replace(std::size_t start, std::size_t finish, const std::string &replacement)
    {
        if (start > finish || finish > value.size() || value.size() - (finish - start) + replacement.size() > maximumBytes)
            return false;
        value.replace(start, finish - start, replacement);
        position = start + replacement.size();
        return true;
    }
    void LineBuffer::left() { position = unicode::previous(value, position); }
    void LineBuffer::right() { position = unicode::next(value, position); }
    void LineBuffer::wordLeft()
    {
        while (position && !word(value[unicode::previous(value, position)]))
            left();
        while (position && word(value[unicode::previous(value, position)]))
            left();
    }
    void LineBuffer::wordRight()
    {
        while (position < value.size() && word(value[position]))
            right();
        while (position < value.size() && !word(value[position]))
            right();
    }
    void LineBuffer::home()
    {
        const auto newline = position ? value.rfind('\n', position - 1) : std::string::npos;
        position = newline == std::string::npos ? 0 : newline + 1;
    }
    void LineBuffer::end()
    {
        const auto newline = value.find('\n', position);
        position = newline == std::string::npos ? value.size() : newline;
    }
    void LineBuffer::backspace()
    {
        if (position)
        {
            const auto start = unicode::previous(value, position);
            replace(start, position, "");
        }
    }
    void LineBuffer::erase()
    {
        if (position < value.size())
            replace(position, unicode::next(value, position), "");
    }
}
