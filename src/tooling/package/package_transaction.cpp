#include "tooling/package/package_transaction.hpp"
#include "tooling/package/package_artifact.hpp"
#include "diagnostics/runtime_error.hpp"
#include <chrono>
#include <algorithm>
#include <iostream>
#include <fstream>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/file.h>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;
namespace jls::packages
{
    namespace
    {
        class ProjectLock
        {
            fs::path path;
#ifdef _WIN32
            HANDLE handle = INVALID_HANDLE_VALUE;
#else
            int handle = -1;
#endif
        public:
            explicit ProjectLock(const fs::path &root) : path(root / ".jls" / "install.lock")
            {
                requireSafeTree(root / ".jls");
                fs::create_directories(path.parent_path());
                requireSafeTree(path);
#ifdef _WIN32
                handle = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE | DELETE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
                if (handle == INVALID_HANDLE_VALUE)
#else
                handle = open(path.c_str(), O_CREAT | O_RDWR, 0600);
                if (handle < 0 || flock(handle, LOCK_EX | LOCK_NB) < 0)
#endif
                    throw JLRuntimeError(JLErrorCode::PACKAGE_REGISTRATION, "Outro processo esta alterando os pacotes deste projeto.", "packages");
            }
            ~ProjectLock()
            {
#ifdef _WIN32
                if (handle != INVALID_HANDLE_VALUE)
                    CloseHandle(handle);
#else
                if (handle >= 0)
                {
                    unlink(path.c_str());
                    flock(handle, LOCK_UN);
                    close(handle);
                }
#endif
            }
        };
        std::string optionalRead(const fs::path &file) { return fs::exists(file) ? readText(file) : std::string{}; }
        void removeOwned(const fs::path &path, const fs::path &owner)
        {
            const auto relative = fs::absolute(path).lexically_normal().lexically_relative(fs::absolute(owner).lexically_normal());
            if (relative.empty() || relative.is_absolute())
                throw JLRuntimeError(JLErrorCode::PACKAGE_REGISTRATION, "Destino de rollback invalido.", "packages");
            for (const auto &part : relative)
                if (part == "..")
                    throw JLRuntimeError(JLErrorCode::PACKAGE_REGISTRATION, "Rollback fora do projeto.", "packages");
            if (fs::exists(path))
            {
                requireSafeTree(path);
                fs::remove_all(path);
            }
        }
        void restore(const fs::path &root, const fs::path &transaction)
        {
            if (!fs::is_regular_file(transaction / "owner") || readText(transaction / "owner") != fs::absolute(root).lexically_normal().u8string())
                throw JLRuntimeError(JLErrorCode::PACKAGE_REGISTRATION, "Diretorio de transacao sem marcador de propriedade valido; arquivos preservados.", "packages");
            const auto state = transaction / "state.json";
            if (!fs::exists(state))
                return;
            JsonDocument doc(readText(state));
            if (textField(doc.value, "phase") == "committed")
                return;
            if (textField(doc.value, "phase") != "committing")
                return;
            const auto backup = transaction / "backup";
            if (fs::exists(backup / "packages"))
            {
                removeOwned(root / ".jls" / "packages", root);
                fs::rename(backup / "packages", root / ".jls" / "packages");
            }
            else if (field(doc.value, "hadPackages").tipo == ValueType::BOOLEAN && !field(doc.value, "hadPackages").booleano)
                removeOwned(root / ".jls" / "packages", root);
            for (const auto name : {"jls.json", "jls.lock"})
            {
                if (fs::exists(backup / name))
                {
                    removeOwned(root / name, root);
                    fs::copy_file(backup / name, root / name);
                }
                else
                    removeOwned(root / name, root);
            }
        }
        std::string lockJson(const std::vector<Package> &plan, const std::string &manifest)
        {
            JsonDocument project(manifest);
            std::string out = "{\"schemaVersion\":1,\"dependencies\":" + mapJson(mapField(project.value, "dependencies")) + ",\"packages\":[";
            bool first = true;
            for (const auto &p : plan)
            {
                if (!first)
                    out += ",";
                first = false;
                out += packageJson(p, true, true);
            }
            return out + "]}\n";
        }
    }
    void applyPlan(const fs::path &root, std::vector<Package> &plan, const std::string &manifest, const std::string &snapshotManifest, const std::string &snapshotLock, bool force)
    {
        const bool hadState = fs::exists(root / ".jls");
        try
        {
            ProjectLock lock(root);
            const auto transaction = root / ".jls" / "transaction";
            if (fs::exists(transaction))
            {
                requireSafeTree(transaction);
                restore(root, transaction);
                removeOwned(transaction, root);
                // A stale transaction is recovered before a new plan may be used.
                throw JLRuntimeError(JLErrorCode::PACKAGE_REGISTRATION, "Transacao interrompida recuperada. Execute novamente para recalcular o plano.", "packages");
            }
            if (optionalRead(root / "jls.json") != snapshotManifest || optionalRead(root / "jls.lock") != snapshotLock)
                throw JLRuntimeError(JLErrorCode::PACKAGE_REGISTRATION, "Projeto mudou durante a confirmacao; recalcule a instalacao.", "packages");
            const bool hadPackages = fs::exists(root / ".jls" / "packages");
            requireSafeTree(root / ".jls" / "packages");
            fs::create_directories(transaction / "new-packages");
            fs::create_directories(transaction / "backup");
            writeText(transaction / "owner", fs::absolute(root).lexically_normal().u8string());
            try
            {
                if (fs::exists(root / "jls.json"))
                    fs::copy_file(root / "jls.json", transaction / "backup" / "jls.json");
                if (fs::exists(root / "jls.lock"))
                    fs::copy_file(root / "jls.lock", transaction / "backup" / "jls.lock");
                const auto installed = readLock(root);
                for (auto &p : plan)
                {
                    const auto target = transaction / "new-packages" / p.name;
                    const auto previous = std::find_if(installed.begin(), installed.end(), [&](const auto &q)
                                                       { return q.name == p.name && q.version == p.version && q.sha256 == p.sha256; });
                    if (!force && previous != installed.end() && fs::exists(root / ".jls" / "packages" / p.name))
                    {
                        verifyInstalled(root, *previous);
                        p.files = previous->files;
                        fs::copy(root / ".jls" / "packages" / p.name, target, fs::copy_options::recursive);
                    }
                    else
                    {
                        std::cout << "Obtendo " << p.name << "@" << p.version << "...\n";
                        const auto archive = PackageDownloader::fetch(p.source, p.sha256, p.size, transaction);
                        PackageInstaller::extract(archive, target);
                        JsonDocument metadata(readText(target / "jls-package.json"));
                        if (packageJson(parsePackage(metadata.value, false), false) != packageJson(p, false))
                            throw JLRuntimeError(JLErrorCode::PACKAGE_MANIFEST, "Metadata do arquivo nao corresponde ao registry: " + p.name, "packages");
                        if (p.type == "module" && !fs::is_regular_file(target / fs::u8path(p.entry)))
                            throw JLRuntimeError(JLErrorCode::PACKAGE_MANIFEST, "Entrada de modulo ausente.", "packages");
                        for (const auto &provider : p.provides)
                            if (!fs::is_regular_file(target / fs::u8path(provider.entry)))
                                throw JLRuntimeError(JLErrorCode::PACKAGE_MANIFEST, "Entrada de provider ausente.", "packages");
                        p.files.clear();
                        for (const auto &file : fs::recursive_directory_iterator(target))
                            if (file.is_regular_file())
                                p.files[file.path().lexically_relative(target).generic_u8string()] = sha256File(file.path());
                    }
                }
                writeText(transaction / "new-manifest", manifest);
                writeText(transaction / "new-lock", lockJson(plan, manifest));
                writeText(transaction / "state.json", "{\"phase\":\"committing\",\"hadPackages\":" + std::string(hadPackages ? "true" : "false") + "}");
                if (hadPackages)
                    fs::rename(root / ".jls" / "packages", transaction / "backup" / "packages");
                fs::rename(transaction / "new-packages", root / ".jls" / "packages");
                if (fs::exists(root / "jls.json"))
                    fs::remove(root / "jls.json");
                fs::rename(transaction / "new-manifest", root / "jls.json");
                if (fs::exists(root / "jls.lock"))
                    fs::remove(root / "jls.lock");
                fs::rename(transaction / "new-lock", root / "jls.lock");
                writeText(transaction / "state.json", "{\"phase\":\"committed\"}");
            }
            catch (...)
            {
                restore(root, transaction);
                removeOwned(transaction, root);
                throw;
            }
            removeOwned(transaction, root);
        }
        catch (...)
        {
            if (!hadState && fs::exists(root / ".jls") && fs::is_empty(root / ".jls"))
                fs::remove(root / ".jls");
            throw;
        }
    }
    void recoverInterrupted(const fs::path &root)
    {
        ProjectLock lock(root);
        const auto transaction = root / ".jls" / "transaction";
        if (!fs::exists(transaction))
            return;
        requireSafeTree(transaction);
        restore(root, transaction);
        removeOwned(transaction, root);
    }
}
