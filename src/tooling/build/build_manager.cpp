#include "tooling/build/build_manager.hpp"
#include "tooling/build/toolchain_manager.hpp"
#include "tooling/package/package.hpp"
#include "tooling/package/package_artifact.hpp"
#include "diagnostics/runtime_error.hpp"
#include "tooling/language/inspector.hpp"
#include "tooling/package/package_metadata.hpp"
#include "runtime/core/object.hpp"
#include "runtime/modules/library_manifest.hpp"
#include <chrono>
#include <atomic>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <set>
#include <stdexcept>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace fs = std::filesystem;
namespace
{
    fs::path executablePath()
    {
#ifdef _WIN32
        std::wstring buffer(32768, L'\0');
        const DWORD size = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (size == 0 || size >= buffer.size())
            throw std::runtime_error("BuildError: não foi possível localizar o runtime atual.");
        buffer.resize(size);
        return fs::path(buffer);
#else
        return fs::canonical("/proc/self/exe");
#endif
    }

    std::string safeName(std::string value)
    {
        value.erase(std::remove_if(value.begin(), value.end(), [](unsigned char ch)
                                   { return !(std::isalnum(ch) || ch == '-' || ch == '_'); }),
                    value.end());
        if (value.empty())
            value = "JLScriptApp";
        return value;
    }

    // Keep only the source files reachable from this entry. Other targets of a
    // development manifest may be private scripts unrelated to the distributable.
    std::map<std::string, std::string> packageManifests(
        const fs::path &root, const jls::inspection::Result &inspection)
    {
        struct Manifest {
            std::map<std::string, std::string> aliases;
            std::set<std::string> sources;
        };
        std::map<fs::path, Manifest> grouped;
        for (const auto &[source, bindings] : inspection.manifestBindings) {
            for (const auto &binding : bindings) {
                auto &group = grouped[binding.manifest];
                group.aliases.emplace(binding.alias, binding.module);
                group.sources.insert(fs::relative(source, binding.manifest.parent_path()).generic_u8string());
            }
        }
        std::map<std::string, std::string> files;
        for (const auto &[manifest, group] : grouped) {
            const auto relative = fs::relative(manifest, root);
            if (relative.empty() || relative.is_absolute() || *relative.begin() == "..")
                throw std::runtime_error("BuildSecurityError: manifesto fora da raiz: " + manifest.u8string());
            std::string text = "imports {\n";
            for (const auto &[alias, module] : group.aliases)
                text += "    #" + module + ": " + jls::packages::quote(alias) + "\n";
            text += "}\nJLScript(src=[";
            for (const auto &source : group.sources) {
                if (text.back() != '[') text += ", ";
                text += jls::packages::quote(source);
            }
            files.emplace(relative.generic_u8string(), text + "]);\n");
        }
        return files;
    }

    void copyTree(const fs::path &source, const fs::path &destination)
    {
        if (!fs::exists(source))
            return;
        fs::create_directories(destination);
        for (const auto &item : fs::recursive_directory_iterator(source))
        {
            const auto canonical=fs::weakly_canonical(item.path());
            const auto inside=fs::relative(canonical,fs::weakly_canonical(source));
            if(inside.empty()||*inside.begin()==".."||fs::is_symlink(item.symlink_status()))
                throw std::runtime_error("BuildSecurityError: recurso fora da pasta autorizada: "+item.path().u8string());
            const fs::path relative = fs::relative(item.path(), source);
            const fs::path target = destination / relative;
            if (item.is_directory())
                fs::create_directories(target);
            else if (item.is_regular_file())
            {
                fs::create_directories(target.parent_path());
                fs::copy_file(item.path(), target, fs::copy_options::overwrite_existing);
            }
        }
    }
}

BuildResult BuildManager::build(const BuildRequest &request)
{
    if (!fs::is_regular_file(request.entry))
        throw std::runtime_error("BuildError: arquivo não encontrado: " + request.entry.u8string());
    const TargetToolchain toolchain = ToolchainManager::inspect(request.target);
    if (request.target != "windows"&&request.target!="windows-x64")
        throw std::runtime_error("BuildTargetUnavailable: target '" + request.target + "' — " + toolchain.status + ". Nenhum artefato falso foi criado.");
    if (!toolchain.ready)
        throw std::runtime_error("BuildToolchainMissing: Windows — " + toolchain.status + ".");

    const fs::path root = fs::weakly_canonical(request.project ? request.project->root : jls::packages::projectRoot(request.entry));
    const auto packageIssues = PackageManager::verifyProject(root);
    if (!packageIssues.empty())
        throw JLRuntimeError(JLErrorCode::PACKAGE_CORRUPT, packageIssues.front(), "build");
    const std::string appName = safeName(request.project ? request.project->name : request.entry.stem().u8string());
    const fs::path runtime = executablePath();
    const fs::path appExecutable=request.output.empty()?root/(request.disc?"disc":"dist")/(request.target=="windows"?"windows":"windows-x64")/appName/(appName+".exe"):fs::absolute(request.output);
    if(appExecutable.extension()!=".exe")throw std::runtime_error("BuildError: --output exige um arquivo .exe.");
    if(fs::weakly_canonical(appExecutable)==fs::weakly_canonical(runtime))throw std::runtime_error("BuildError: output nao pode substituir o runtime em execucao.");
    jls::inspection::Options inspectionOptions;inspectionOptions.deep=true;inspectionOptions.backend="packaged";
    const auto inspection=jls::inspection::inspect(request.entry,inspectionOptions);
    if(!inspection.success)throw JLRuntimeError(JLErrorCode::DRIVER_INCOMPATIBLE,"JL-BUILD: verificacao previa falhou.\n"+inspection.report.toJson(),"build",{},{},{},{},"Execute jls check <entrada> --deep para os diagnosticos; nenhum artefato foi publicado.");
    const fs::path output=appExecutable.parent_path();
    const std::string resourceName=appExecutable.filename().u8string()+".resources";
    const fs::path anchor=fs::weakly_canonical(root/".jls"/"build-staging");
    const auto anchorRelative=fs::relative(anchor,root);
    if(anchorRelative.empty()||*anchorRelative.begin()=="..")throw std::runtime_error("BuildSecurityError: staging fora do projeto.");
    fs::create_directories(anchor);
    static std::atomic<unsigned long> sequence{0};
    const fs::path stage=anchor/("stage-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+"-"+std::to_string(sequence++));
    if(!fs::create_directory(stage))throw std::runtime_error("BuildError: staging ja existe.");
    struct Cleanup{fs::path path,parent;~Cleanup(){std::error_code error;if(path.parent_path()==parent&&path.filename().u8string().rfind("stage-",0)==0)fs::remove_all(path,error);}} cleanup{stage,anchor};
    const auto manifests = packageManifests(root, inspection);
    std::string projectDirectory = "project";
    if (!manifests.empty()) {
        // A changed manifest set must never pick up stale aliases left by an
        // older installation at the same output path.
        const auto index = stage / "manifest-index.tmp";
        jls::packages::writeText(index, jls::packages::mapJson(manifests));
        projectDirectory += "-" + jls::packages::sha256File(index);
        fs::remove(index);
    }
    const auto project = stage / resourceName / projectDirectory;
    fs::create_directories(project);
    std::vector<std::string> sources;
    for(auto &file:inspection.files){const auto canonical=fs::weakly_canonical(file);const auto relative=fs::relative(canonical,root);
        if(relative.empty()||*relative.begin()==".."||relative.is_absolute())throw std::runtime_error("BuildSecurityError: import fora da raiz do projeto: "+file.u8string());
        fs::create_directories((project/relative).parent_path());fs::copy_file(canonical,project/relative);sources.push_back(relative.generic_u8string());
    }
    for (const auto &[relative, contents] : manifests) {
        const auto target = project / fs::u8path(relative);
        fs::create_directories(target.parent_path());
        jls::packages::writeText(target, contents);
    }
    const auto relativeEntry=fs::relative(fs::weakly_canonical(request.entry),root);
    if(fs::is_regular_file(root/"jls.project"))fs::copy_file(root/"jls.project",project/"jls.project");
    copyTree(root/"assets",project/"assets");
    PackageManager::bundleProject(root,project);
    fs::copy_file(runtime,stage/appExecutable.filename());
    for (const auto &item : fs::directory_iterator(runtime.parent_path()))
        if (item.is_regular_file() && item.path().extension() == ".dll")
            fs::copy_file(item.path(),stage/item.path().filename());
    if (!fs::exists(project/"jls.json") && !fs::exists(project/"jls.project"))
        jls::packages::writeText(project/"jls.json", "{}\n");
    const auto entry=(fs::u8path(resourceName)/projectDirectory/relativeEntry).generic_u8string();
    const auto settings="entry="+entry+"\nmode="+(request.mode==BuildMode::Release?std::string("release"):std::string("debug"))+"\n";
    jls::packages::writeText(stage/(appExecutable.filename().u8string()+".app"),settings);
    // Retain the historical Windows layout alongside the new per-executable
    // launcher manifest, so existing target builds remain compatible.
    if(request.target=="windows"&&request.output.empty()&&!request.disc){
        jls::packages::writeText(stage/"jls.app",settings);fs::copy_file(request.entry,stage/"app.jls");copyTree(root/"assets",stage/"assets");
        jls::packages::writeText(stage/"build-info.txt","name="+appName+"\ntarget=windows\nmode="+(request.mode==BuildMode::Release?std::string("release"):std::string("debug"))+"\n");
    }
    if(request.project){
        const auto &m=*request.project;
        jls::packages::writeText(stage/"jls-app.json", "{\"name\":"+jls::packages::quote(m.name)+",\"version\":"+jls::packages::quote(m.version)+",\"applicationId\":"+jls::packages::quote(m.packageId)+"}\n");
    }
    std::map<std::string,std::string> hashes;for(auto &item:fs::recursive_directory_iterator(stage))if(item.is_regular_file())hashes[fs::relative(item.path(),stage).generic_u8string()]=jls::packages::sha256File(item.path());
    const auto manifest="{\"schemaVersion\":1,\"backend\":\"packaged\",\"target\":"+jls::packages::quote(request.target)+",\"entry\":"+jls::packages::quote(entry)+",\"mode\":"+jls::packages::quote(request.mode==BuildMode::Release?"release":"debug")+",\"runtimeOptimization\":\"prebuilt runtime\",\"workingDirectory\":\"caller\",\"files\":"+jls::packages::mapJson(hashes)+"}\n";
    jls::packages::writeText(stage/(appExecutable.filename().u8string()+".build.json"),manifest);
    fs::create_directories(output);
    // Publish the PE last, after every dependency has been copied successfully.
    for(auto &item:fs::recursive_directory_iterator(stage))if(item.is_regular_file()&&item.path()!=stage/appExecutable.filename()){
        const auto destination=output/fs::relative(item.path(),stage);fs::create_directories(destination.parent_path());fs::copy_file(item.path(),destination,fs::copy_options::overwrite_existing);
    }
    fs::copy_file(stage/appExecutable.filename(),appExecutable,fs::copy_options::overwrite_existing);
    return {appExecutable,request.target};
}

void BuildManager::clean(const fs::path &root, bool all)
{
    const fs::path absolute = fs::absolute(root);
    const fs::path build = absolute / "build";
    const fs::path cache = absolute / ".jls" / "build-cache";
    if (fs::exists(build))
        fs::remove_all(build);
    if (fs::exists(cache))
        fs::remove_all(cache);
    if (all)
    {
        const fs::path dist = absolute / "dist";
        if (fs::exists(dist))
            fs::remove_all(dist);
    }
}
