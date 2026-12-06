#pragma once
#include "application/cli/system/permission_broker.hpp"
#include <string>
#include <vector>
namespace jls::terminal { class TerminalBackend; }

namespace jls::system
{
class SystemCompanion
{
public:
    static int execute(const std::vector<std::string>& arguments, const RequestContext& request, terminal::TerminalBackend* input = nullptr);
    static int external(const std::string& command, const RequestContext& request);
};
}
