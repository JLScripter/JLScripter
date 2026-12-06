#include "tooling/language/native_metadata.hpp"
#include "native_completion.hpp"
#include "std/universal/metadata.hpp"
#include "std/common/productivity.hpp"
#include "runtime/collections/collection_methods.hpp"
#include "runtime/http/api_contract.hpp"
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
        const auto typeName=[](ValueType t)->std::string {
            switch(t){case ValueType::LISTA:return "list";case ValueType::OBJECT:return "object";case ValueType::STRING:return "string";case ValueType::NUMBER:return "number";case ValueType::BOOLEAN:return "boolean";default:return "any";}
        };
        using namespace jls::productivity;
        auto roots=base.objeto->obter("roots");
        for(const auto& e:contracts()){
            if(!roots.objeto->existe(e.module))continue;
            auto children=roots.objeto->obter(e.module).objeto->obter("children");
            auto schema=object();auto& o=*schema.objeto;
            o.definir("kind",Value::fromString("function"));o.definir("documentation",Value::fromString(e.spec.documentation));
            o.definir("returnType",Value::fromString(e.spec.returns.types.empty()?"any":typeName(e.spec.returns.types.front())));
            std::size_t minimum=0;Args params;
            for(const auto& p:e.spec.parameters){auto param=object();param.objeto->definir("name",Value::fromString(p.name));param.objeto->definir("optional",Value::fromBoolean(!p.required));param.objeto->definir("type",Value::fromString(p.types.empty()?"any":typeName(p.types.front())));params.push_back(param);if(p.required)++minimum;}
            o.definir("minArgs",Value::fromNumber(minimum));o.definir("maxArgs",Value::fromNumber(params.size()));o.definir("parameters",list(std::move(params)));
            children.objeto->definir(e.spec.name,schema);for(const auto& alias:e.spec.aliases)children.objeto->definir(alias,schema);
        }
        auto listChildren=base.objeto->obter("types").objeto->obter("List").objeto->obter("children");
        for(const auto& m:Collections::methods())if(m.type==ValueType::LISTA){
            if(listChildren.objeto->existe(m.name)&&listChildren.objeto->existe(m.alias))continue;
            auto schema=object();auto& o=*schema.objeto;o.definir("kind",Value::fromString("method"));o.definir("returnType",Value::fromString(m.returns));o.definir("minArgs",Value::fromNumber(m.minArgs));o.definir("maxArgs",Value::fromNumber(m.maxArgs));o.definir("mutates",Value::fromBoolean(m.mutates));o.definir("documentation",Value::fromString(m.documentation));
            std::istringstream names(m.parameters);std::string name;Args params;while(std::getline(names,name,',')){auto p=object();p.objeto->definir("name",Value::fromString(name));p.objeto->definir("optional",Value::fromBoolean(params.size()>=m.minArgs));params.push_back(p);}o.definir("parameters",list(std::move(params)));
            listChildren.objeto->definir(m.name,schema);listChildren.objeto->definir(m.alias,schema);
        }
        // Preserve existing generated descriptions, but expose newly registered
        // HTTP contract members even before the external editor is regenerated.
#define JLS_API_MEMBER(owner,name,kind,result,min,max,params,doc) \
        {auto type=base.objeto->obter("types").objeto->obter(#owner);auto children=type.objeto->obter("children");if(!children.objeto->existe(#name)){auto schema=object();auto& o=*schema.objeto;o.definir("kind",Value::fromString(#kind));o.definir("returnType",Value::fromString(#result));o.definir("minArgs",Value::fromNumber(min));o.definir("maxArgs",Value::fromNumber(max));o.definir("documentation",Value::fromString(doc));Args values;std::istringstream stream(params);std::string parameter;while(std::getline(stream,parameter,',')){auto p=object();p.objeto->definir("name",Value::fromString(parameter));p.objeto->definir("optional",Value::fromBoolean(values.size()>=min));values.push_back(p);}o.definir("parameters",list(std::move(values)));children.objeto->definir(#name,schema);}}
#include "runtime/http/api_contract.def"
#undef JLS_API_MEMBER
        auto api=roots.objeto->obter("api").objeto->obter("children");
        if(!api.objeto->existe("head")){auto schema=object();auto& o=*schema.objeto;o.definir("kind",Value::fromString("function"));o.definir("returnType",Value::fromString("ApiRequest"));o.definir("minArgs",Value::fromNumber(1));o.definir("maxArgs",Value::fromNumber(2));o.definir("documentation",Value::fromString("HEAD assincrono: url e configuracao opcional."));Args params;for(const auto* name:{"url","config"}){auto p=object();p.objeto->definir("name",Value::fromString(name));p.objeto->definir("optional",Value::fromBoolean(!params.empty()));params.push_back(p);}o.definir("parameters",list(std::move(params)));api.objeto->definir("head",schema);}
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
    if (object.tipo()=="ApiClient" || object.tipo()=="ApiResponse" || object.tipo()=="ApiRequest") {
        auto members=generated::members(object.tipo());
        for(const auto& m:ApiContract::members)if(object.tipo()==m.owner && std::find(members.begin(),members.end(),m.name)==members.end())members.emplace_back(m.name);
        std::sort(members.begin(),members.end());return members;
    }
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
