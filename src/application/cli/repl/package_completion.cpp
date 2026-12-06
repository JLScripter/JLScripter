#include "application/cli/repl/package_completion.hpp"
#include "application/cli/user_paths.hpp"
#include "tooling/package/package_metadata.hpp"
#include "runtime/core/list.hpp"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <set>

namespace jls::repl
{
std::vector<std::string> localPackageNames()
{
    namespace fs=std::filesystem;
    static fs::path previous;
    static std::string previousSource;
    static std::chrono::steady_clock::time_point refreshed{};
    static std::vector<std::string> cache;
    const auto cwd=fs::current_path();
    const char* setting=std::getenv("JLS_PACKAGE_REGISTRY");
    const std::string source=setting?setting:"";
    const auto now=std::chrono::steady_clock::now();
    if(previous==cwd && previousSource==source && now-refreshed<std::chrono::seconds(2))return cache;
    previous=cwd;previousSource=source;refreshed=now;cache.clear();
    std::set<std::string> names;
    const auto add=[&](const std::string& name) {
        if(!name.empty() && name.size()<=128 && std::all_of(name.begin(),name.end(),[](unsigned char c){return (c>='a'&&c<='z') || (c>='0'&&c<='9') || c=='-' || c=='_';}))names.insert(name);
    };
    try {
        const std::vector<fs::path> directories{cwd/".jls"/"packages",UserPaths::packageCache()};
        for(const auto& directory:directories) {
            std::error_code error;
            auto it=fs::directory_iterator(directory,fs::directory_options::skip_permission_denied,error);
            for(unsigned int count=0;!error && it!=fs::directory_iterator{} && count<256;it.increment(error),++count)
                if(it->is_directory(error))add(it->path().filename().u8string());
        }
        // Completion only reads an explicitly configured local catalog. HTTPS
        // registries are intentionally ignored; Tab never starts a request.
        const auto catalog=source.empty()?cwd/"registry"/"index.json":fs::u8path(source);
        std::error_code error;
        if(source.find("://")==std::string::npos && fs::is_regular_file(catalog,error)) {
            packages::JsonDocument doc(packages::readText(catalog,512*1024));
            const auto entries=packages::field(doc.value,"packages");
            if(entries.tipo==ValueType::LISTA && entries.lista) {
                std::size_t count=0;for(const auto& entry:entries.lista->valores) {
                    if(++count>4096)break;
                    add(packages::textField(entry,"name"));
                }
            }
        }
    }catch(const std::exception&) { /* Missing/offline metadata has no UI side effects. */ }
    cache.assign(names.begin(),names.end());return cache;
}
}
