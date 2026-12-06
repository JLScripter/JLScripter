#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace jls::repl
{
namespace unicode
{
std::size_t next(const std::string& text, std::size_t offset);
std::size_t previous(const std::string& text, std::size_t offset);
int width(const std::string& text);
std::string sanitize(const std::string& text, bool multiline = false);
}

class LineBuffer
{
public:
    static constexpr std::size_t maximumBytes = 1024 * 1024;
    const std::string& text() const noexcept { return value; }
    std::size_t cursor() const noexcept { return position; }
    bool set(std::string text);
    bool insert(const std::string& text);
    bool replace(std::size_t start, std::size_t end, const std::string& replacement);
    void left();
    void right();
    void wordLeft();
    void wordRight();
    void home();
    void end();
    void backspace();
    void erase();
private:
    std::string value;
    std::size_t position = 0;
};
}
