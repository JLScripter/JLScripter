#pragma once
#include <filesystem>

namespace jls::system
{
enum class Origin { UserTyped, ExtensionRequest, AiRequest, RemoteRequest, RedirectedInput, Paste };
enum class Capability { ReadWorkspace, WriteWorkspace, ExecuteProcess, Network, SystemInfo, OpenExternal, Registry, FutureRemote };
enum class Decision { Allow, Confirm, Deny };
struct RequestContext
{
    Origin origin = Origin::RemoteRequest;
    bool trusted = false;
    bool explicitAction = false;
    bool withinWorkspace = false;
    std::filesystem::path workspace = {};
};
class PermissionBroker
{
public:
    static Decision authorize(const RequestContext& request, Capability capability);
    static bool within(const std::filesystem::path& path, const std::filesystem::path& workspace);
};
}
