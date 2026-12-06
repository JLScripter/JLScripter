#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

class BackgroundProcess
{
public:
    BackgroundProcess(const std::string& executable, const std::vector<std::string>& arguments);
    ~BackgroundProcess();
    BackgroundProcess(const BackgroundProcess&) = delete;
    BackgroundProcess& operator=(const BackgroundProcess&) = delete;

    std::optional<int> status();
    int wait();
    void stop();

private:
    struct Native;
    std::unique_ptr<Native> native;
    std::optional<int> result;

    std::optional<int> poll(bool block);
};

