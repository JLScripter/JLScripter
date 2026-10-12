#pragma once

#include <string>
#include <vector>

class ReplHistory
{
public:
    void load();
    void add(const std::string& command);
    const std::vector<std::string>& entries() const noexcept;

private:
    static bool isSensitive(const std::string& command);
    void save() const;
    std::vector<std::string> commands;
};
