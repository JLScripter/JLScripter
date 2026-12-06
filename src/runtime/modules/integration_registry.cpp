#include "runtime/modules/integration_registry.hpp"
#include "tooling/package/package_metadata.hpp"
#include "diagnostics/runtime_error.hpp"
namespace jls::packages
{
    namespace
    {
        thread_local std::filesystem::path projectContext;
    }
    std::filesystem::path IntegrationRegistry::context() { return projectContext.empty() ? std::filesystem::current_path() : projectContext; }
    void IntegrationRegistry::setContext(const std::filesystem::path &start) { projectContext = start; }
    std::optional<InstalledProvider> IntegrationRegistry::find(const std::string &id, const std::filesystem::path &start)
    {
        const auto root = projectRoot(start.empty() ? context() : start);
        if (std::filesystem::exists(root / ".jls" / "install.lock") || std::filesystem::exists(root / ".jls" / "transaction"))
            throw JLRuntimeError(JLErrorCode::PACKAGE_REGISTRATION, "Pacotes em transacao; tente novamente apos jls install.", "packages");
        for (const auto &p : readLock(root))
            for (const auto &provider : p.provides)
                if (provider.id == id)
                {
                    verifyInstalled(root, p);
                    const auto directory = root / ".jls" / "packages" / p.name;
                    return InstalledProvider{p.name, p.version, provider.id, provider.kind, directory, directory / std::filesystem::u8path(provider.entry)};
                }
        return std::nullopt;
    }
    std::optional<InstalledProvider> IntegrationRegistry::module(const std::string &name, const std::filesystem::path &start)
    {
        const auto root = projectRoot(start.empty() ? context() : start);
        if (std::filesystem::exists(root / ".jls" / "install.lock") || std::filesystem::exists(root / ".jls" / "transaction"))
            throw JLRuntimeError(JLErrorCode::PACKAGE_REGISTRATION, "Pacotes em transacao.", "packages");
        for (const auto &p : readLock(root))
            for (const auto &module : p.modules)
                if (module == name)
                {
                    verifyInstalled(root, p);
                    const auto directory = root / ".jls" / "packages" / p.name;
                    return InstalledProvider{p.name, p.version, name, "module", directory, directory / std::filesystem::u8path(p.entry)};
                }
        return std::nullopt;
    }
}
