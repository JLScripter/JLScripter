#pragma once
#include "application/cli/bridge/bridge_protocol.hpp"
#include <memory>
#include <filesystem>

namespace jls::bridge
{
struct BridgeStatus
{
    bool connected=false;
    std::filesystem::path workspace;
    std::string sessionId;
};
class LocalBridge
{
public:
    LocalBridge();
    ~LocalBridge();
    LocalBridge(const LocalBridge&)=delete;
    LocalBridge& operator=(const LocalBridge&)=delete;
    void start(bool enabled);
    BridgeStatus status() const;
    bool take(Message& request, bool idle);
    void setIdle(bool idle);
    void setExecuting(bool running);
    void clearScreen();
    void reply(const Message& request, int exitCode, const std::string& error="");
    bool validateRun(const Message& request, std::string& error) const;
private:
    struct State;
    std::unique_ptr<State> state;
};
}
