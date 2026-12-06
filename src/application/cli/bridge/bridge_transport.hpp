#pragma once
#include <memory>
#include <string>

namespace jls::bridge
{
// Machine protocol transport, independent of the terminal's human I/O.
class BridgeTransport
{
public:
    virtual ~BridgeTransport() = default;
    virtual bool read(std::string& bytes) = 0;
    virtual bool write(const std::string& bytes) = 0;
    virtual void close() = 0;
    static std::unique_ptr<BridgeTransport> connectLocalPipe(const std::string& name, unsigned long serverPid);
};
}
