#include "runtime/security/permission_broker.hpp"
#include <algorithm>
#include <cwctype>

namespace jls::system
{
    Decision PermissionBroker::authorize(const RequestContext &request, Capability capability)
    {
        if (request.origin == Origin::RemoteRequest || capability == Capability::FutureRemote)
            return Decision::Deny;
        if (request.origin == Origin::ExtensionRequest && !request.trusted)
            return Decision::Deny;
        if (request.origin == Origin::UserTyped && request.explicitAction)
            return Decision::Allow;
        if (capability == Capability::SystemInfo)
            return Decision::Allow;
        if (request.origin == Origin::AiRequest)
            return capability == Capability::ReadWorkspace && request.withinWorkspace ? Decision::Allow : Decision::Deny;
        if (request.origin == Origin::ExtensionRequest)
        {
            if (!request.trusted)
                return Decision::Deny;
            if (capability == Capability::ReadWorkspace && request.withinWorkspace)
                return Decision::Allow;
            if (capability == Capability::ExecuteProcess && request.withinWorkspace && request.explicitAction)
                return Decision::Allow;
            return Decision::Confirm;
        }
        return capability == Capability::ReadWorkspace ? Decision::Allow : Decision::Deny;
    }
    bool PermissionBroker::within(const std::filesystem::path &path, const std::filesystem::path &workspace)
    {
        if (workspace.empty() || path.empty() || !path.is_absolute() || !workspace.is_absolute())
            return false;
        const auto contains = [](const auto &root, const auto &file)
        {
            auto part=file.begin();
            for (auto parent=root.begin(); parent!=root.end(); ++parent,++part) {
                if(part==file.end())return false;
#ifdef _WIN32
                auto a=parent->wstring(), b=part->wstring();
                std::transform(a.begin(),a.end(),a.begin(),std::towlower);
                std::transform(b.begin(),b.end(),b.begin(),std::towlower);
                if(a!=b)return false;
#else
                if(*parent!=*part)return false;
#endif
            }
            return true;
        };
        // Reject outside/UNC paths lexically before asking the filesystem about
        // the supplied target. Resolve links only for paths inside the workspace.
        if(!contains(workspace.lexically_normal(),path.lexically_normal()))return false;
#ifdef _WIN32
        for(const auto& component:path.relative_path())
            if(component.wstring().find(L':')!=std::wstring::npos)return false;
#endif
        std::error_code error;
        const auto root = std::filesystem::weakly_canonical(workspace, error);
        if (error)
            return false;
        const auto file = std::filesystem::weakly_canonical(path, error);
        if (error)
            return false;
        return contains(root,file);
    }
}

