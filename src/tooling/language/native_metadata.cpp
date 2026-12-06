#include "tooling/language/native_metadata.hpp"
#include "native_completion.hpp"
#include "std/universal/metadata.hpp"
#include "std/json/json_parser.hpp"
#include "runtime/core/object.hpp"
#include "runtime/core/list.hpp"
#include <algorithm>
#include <cstdlib>
#include <memory>
#include <typeinfo>
#ifdef __GNUG__
#include <cxxabi.h>
#endif

namespace jls::metadata
{
const char *inspectionCatalog() {
    static const std::string data=[] {
        auto base=jsonParsear(generated::inspectionCatalog), patch=jsonParsear(jls::universal::metadata);
        auto imports=base.objeto->obter("imports");
        for(const auto& item:patch.objeto->obter("imports").lista->valores)if(!imports.lista->contem(item))imports.lista->adicionar(item);
        std::sort(imports.lista->valores.begin(),imports.lista->valores.end(),[](const Value& a,const Value& b){return a.texto<b.texto;});
        for(const auto* section:{"roots","types"}){
            auto dest=base.objeto->obter(section);auto src=patch.objeto->obter(section);
            for(const auto& item:src.objeto->itens()){
                if(!dest.objeto->existe(item.first)){dest.objeto->definir(item.first,item.second);continue;}
                auto children=dest.objeto->obter(item.first).objeto->obter("children");
                for(const auto& member:item.second.objeto->obter("children").objeto->itens())children.objeto->definir(member.first,member.second);
            }
        }
        auto dest=base.objeto->obter("builtins"),src=patch.objeto->obter("builtins");
        for(const auto& item:src.objeto->itens())dest.objeto->definir(item.first,item.second);
        return base.toJson();
    }();return data.c_str();
}
std::vector<std::string> nativeMembers(const NativeObject& object)
{
    if(object.tipo()=="ui-window") {
        auto result=generated::members("UIWindow");
        for(const auto* name:{"wind","exportHtml","exportarHtml"})if(std::find(result.begin(),result.end(),name)==result.end())result.emplace_back(name);
        std::sort(result.begin(),result.end());return result;
    }
    // A native handle may represent several public types with one C++ class.
    if (auto members = generated::members(object.tipo()); !members.empty()) return members;
#if defined(__GXX_RTTI) || defined(_CPPRTTI)
    std::string type=typeid(object).name();
#ifdef __GNUG__
    int status=0;
    std::unique_ptr<char,decltype(&std::free)> decoded(abi::__cxa_demangle(type.c_str(),nullptr,nullptr,&status),std::free);
    if(status || !decoded)return {};
    type=decoded.get();
#else
    if(type.rfind("class ",0)==0)type.erase(0,6);
    else if(type.rfind("struct ",0)==0)type.erase(0,7);
#endif
    if(type.find('<')!=std::string::npos)return {};
    const auto scope=type.rfind("::");if(scope!=std::string::npos)type.erase(0,scope+2);
    return generated::members(type);
#else
    (void)object;return {};
#endif
}
}
