#pragma once

#include <string>
#include <vector>

class ReplHistory
{
public:
    void configure(bool enabled, std::size_t limit);
    static bool isSensitive(const std::string& command);
    void load();
    void add(const std::string& command);
    void clear();
    const std::vector<std::string>& entries() const noexcept;

private:
    void save() const;
    std::vector<std::string> commands;
    bool enabled = true;
    std::size_t limit = 1000;
};
