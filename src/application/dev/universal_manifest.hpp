#pragma once
#include "tooling/build/project_manifest.hpp"
#include "tooling/package/package_metadata.hpp"
#include "runtime/core/object.hpp"
#include <stdexcept>

namespace UniversalManifest {
namespace fs=std::filesystem;
inline Value field(const Value&v,const std::string&k){return v.tipo==ValueType::NULL_VALUE?Value::null():jls::packages::field(v,k);}
inline void check(bool b,const std::string& s){if(!b)throw std::runtime_error("PackageConfigError: "+s);}
inline std::string text(const Value& v,const std::string& k,const std::string& fallback={},bool allowEmpty=false){
    const auto x=field(v,k);if(x.tipo==ValueType::NULL_VALUE)return fallback;
    check(x.tipo==ValueType::STRING&&(allowEmpty||!x.texto.empty())&&x.texto.find('\0')==std::string::npos,k+" deve ser texto valido");return x.texto;
}
inline Value object(const Value&v,const std::string&k){auto x=field(v,k);check(x.tipo==ValueType::NULL_VALUE||x.tipo==ValueType::OBJECT,k+" deve ser objeto");return x;}
inline bool inside(const fs::path& root,const fs::path& path){auto rel=fs::weakly_canonical(path).lexically_relative(fs::weakly_canonical(root));return !rel.empty()&&!rel.is_absolute()&&*rel.begin()!="..";}
inline fs::path relativePath(const fs::path& root,const std::string&s){auto p=fs::u8path(s);check(!p.empty()&&!p.is_absolute()&&!p.has_root_name()&&inside(root,root/p),"caminho fora do projeto: "+s);return p;}
inline thread_local const JlsProjectManifest* activeProject=nullptr;
struct Active {const JlsProjectManifest* previous;explicit Active(const JlsProjectManifest& m):previous(activeProject){activeProject=&m;}~Active(){activeProject=previous;}};
struct Config {
    JlsProjectManifest manifest;
    std::string kind = "disc", profile = "release";
    std::string description, author, platform;
    bool pwa = false;
};
inline std::optional<Config> load(const fs::path&root){
    const auto file=root/"package.json";if(!fs::is_regular_file(file))return {};
    jls::packages::JsonDocument doc(jls::packages::readText(file));check(doc.value.tipo==ValueType::OBJECT,"package.json deve ser objeto");
    auto j=object(doc.value,"jlscript");if(j.tipo==ValueType::NULL_VALUE)return {};
    Config c;c.manifest.root=fs::canonical(root);auto& m=c.manifest;
    auto app=object(j,"app"), build=object(j,"build");
    m.name=text(app,"name",text(doc.value,"name",root.filename().u8string()));
    m.version=text(doc.value,"version","1.0.0");m.packageId=text(app,"id");m.icon=text(app,"icon");
    c.description = text(doc.value, "description", {}, true);
    const auto author = field(doc.value, "author");
    if (author.tipo == ValueType::OBJECT)
        c.author = text(author, "name", {}, true);
    else
        c.author = text(doc.value, "author", {}, true);
    c.platform = text(j, "platform");
    check(c.platform.empty() || c.platform == "windows-x64" || c.platform == "wasm",
          "platform deve ser windows-x64 ou wasm");
    m.entry=relativePath(root,text(j,"entry","app.jls"));if(!m.icon.empty())relativePath(root,m.icon);
    c.kind=text(build,"target","disc");check(c.kind=="disc"||c.kind=="dist"||c.kind=="native","build.target deve ser disc, dist ou native");
    c.profile=text(build,"profile","release");check(c.profile=="release"||c.profile=="debug"||c.profile=="development","perfil invalido");
    auto p=field(build,"pwa");check(p.tipo==ValueType::NULL_VALUE||p.tipo==ValueType::BOOLEAN,"pwa deve ser booleano");c.pwa=p.tipo==ValueType::BOOLEAN&&p.booleano;
    // Do not pretend to enforce a capability policy which the packaged runtime does not enforce.
    auto sec=object(j,"security");check(sec.tipo==ValueType::NULL_VALUE||(sec.objeto&&sec.objeto->tamanho()==0),"security: politicas personalizadas ainda nao sao aplicadas pelo runtime; build bloqueado");
    const auto permissions = object(j, "permissions");
    check(permissions.tipo == ValueType::NULL_VALUE ||
          (permissions.objeto && permissions.objeto->tamanho() == 0),
          "permissions: politicas personalizadas ainda nao sao aplicadas pelo runtime; build bloqueado");
    auto out=object(j,"output");check(out.tipo==ValueType::NULL_VALUE||(out.objeto&&out.objeto->tamanho()==0),"output personalizado ainda nao suportado; use disc/ ou dist/");
    return c;
}
inline std::string metadata(const Config& c, const fs::path& entry, const std::string& target, const std::string& profile)
{
    return jls::packages::mapJson({
        {"name", c.manifest.name}, {"version", c.manifest.version},
        {"description", c.description}, {"author", c.author},
        {"applicationId", c.manifest.packageId}, {"entry", entry.generic_u8string()},
        {"profile", profile}, {"platform", target == "dist" ? "wasm" : "windows-x64"}
    }) + "\n";
}
}
