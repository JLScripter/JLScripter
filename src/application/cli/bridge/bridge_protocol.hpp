#pragma once
#include <string>

namespace jls::bridge
{
struct Message
{
    std::string type, id, operation, path, token, workspace;
    bool trusted=false, explicitAction=false;
};
class BridgeProtocol
{
public:
    static constexpr unsigned int version=1;
    static constexpr unsigned int maximumFrame=65536;
    static Message decode(const std::string& frame);
    static std::string quote(const std::string& value);
    static bool sameSecret(const std::string& first,const std::string& second);
};
}
