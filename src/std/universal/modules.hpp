#pragma once
#include "std/universal/visual.hpp"
#include "std/common/module_utils.hpp"
#include "runtime/core/module.hpp"
#include "runtime/files/file_service.hpp"
#include "network/http/client/http_client.hpp"
#include <cmath>
#include <memory>
#include <limits>
#include <numeric>
namespace jls::universal {
using Args=std::vector<Value>;
inline Value strings(const std::vector<std::string>& v){auto l=std::make_shared<List>();for(auto& s:v)l->adicionar(Value::fromString(s));return Value::fromOwnedLista(l);}
inline Value numbers(const std::vector<double>& v){auto l=std::make_shared<List>();for(auto x:v){if(!std::isfinite(x))throw std::runtime_error("NumericError: nonfinite result");l->adicionar(Value::fromNumber(x));}return Value::fromOwnedLista(l);}
inline std::vector<double> numeric(const Value& v){if(v.tipo!=ValueType::LISTA||!v.lista||v.lista->valores.empty()||v.lista->valores.size()>1000000)throw std::runtime_error("VectorError: expected nonempty list (max 1000000)");std::vector<double> r; r.reserve(v.lista->valores.size());for(auto& x:v.lista->valores){if(x.tipo!=ValueType::NUMBER||!std::isfinite(x.numero))throw std::runtime_error("VectorError: expected finite numbers");r.push_back(x.numero);}return r;}
inline double checked(double v){if(!std::isfinite(v))throw std::runtime_error("NumericError: nonfinite result");return v;}
inline double norm(const std::vector<double>& a){double n=0;for(auto x:a)n=std::hypot(n,x);return checked(n);}
inline std::pair<std::vector<double>,std::vector<double>> pair(const Args& args,const char* name){ModuleUtils::quantidade(args,2,2,name);auto a=numeric(args[0]),b=numeric(args[1]);if(a.size()!=b.size())throw std::runtime_error("VectorError: dimension mismatch");return {std::move(a),std::move(b)};}
inline std::unique_ptr<Module> iconModule(){auto m=std::make_unique<Module>("icons");
 m->definirNativo("listar",[](const Args& a){ModuleUtils::quantidade(a,0,0,"icons.listar");std::vector<std::string> v;for(auto& e:icons())v.push_back(e.first);return strings(v);});
 m->definirNativo("buscar",[](const Args& a){ModuleUtils::quantidade(a,1,1,"icons.buscar");auto s=ModuleUtils::texto(a,0,"icons.buscar");std::vector<std::string> v;for(auto& e:icons())if(e.first.find(s)!=std::string::npos)v.push_back(e.first);return strings(v);});
 m->definirNativo("existe",[](const Args& a){ModuleUtils::quantidade(a,1,1,"icons.existe");return Value::fromBoolean(icons().count(ModuleUtils::texto(a,0,"icons.existe"))!=0);});
 m->definirNativo("svg",[](const Args& a){ModuleUtils::quantidade(a,1,2,"icons.svg");return Value::fromString(iconSvg(ModuleUtils::texto(a,0,"icons.svg"),a.size()==2?ModuleUtils::texto(a,1,"icons.svg"):"#a78bfa"));});
 m->definirNativo("dataUri",[](const Args& a){ModuleUtils::quantidade(a,1,2,"icons.dataUri");return Value::fromString(svgData(iconSvg(ModuleUtils::texto(a,0,"icons.dataUri"),a.size()==2?ModuleUtils::texto(a,1,"icons.dataUri"):"#a78bfa")));});
 m->definirAliasNativo("list","listar");m->definirAliasNativo("search","buscar");m->definirAliasNativo("exists","existe");return m;}
inline std::unique_ptr<Module> windModule(){auto m=std::make_unique<Module>("jlswind");
 m->definirNativo("classes",[](const Args& a){ModuleUtils::quantidade(a,0,0,"jlswind.classes");std::vector<std::string> v;for(auto& e:utilities())v.push_back(e.first);return strings(v);});
 m->definirNativo("css",[](const Args& a){ModuleUtils::quantidade(a,1,1,"jlswind.css");return Value::fromString(utilityCss(ModuleUtils::texto(a,0,"jlswind.css")));});
 m->definirNativo("existe",[](const Args& a){ModuleUtils::quantidade(a,1,1,"jlswind.existe");return Value::fromBoolean(utilities().count(ModuleUtils::texto(a,0,"jlswind.existe"))!=0);});
 m->definirAliasNativo("exists","existe");return m;}
inline std::unique_ptr<Module> assetModule(){auto m=std::make_unique<Module>("assets");
 m->definirNativo("existe",[](const Args& a){ModuleUtils::quantidade(a,1,1,"assets.existe");return Value::fromBoolean(jls::files::FileService::local().exists(ModuleUtils::texto(a,0,"assets.existe")));});
 m->definirNativo("info",[](const Args& a){ModuleUtils::quantidade(a,1,1,"assets.info");auto i=jls::files::FileService::local().info(ModuleUtils::texto(a,0,"assets.info"));auto o=std::make_shared<Object>();o->definir("caminho",Value::fromString(i.path.u8string()));o->definir("tipo",Value::fromString(i.type));o->definir("tamanho",Value::fromNumber(static_cast<double>(i.size)));o->definir("existe",Value::fromBoolean(i.exists));o->definir("extensao",Value::fromString(i.path.extension().u8string()));return Value::fromOwnedObject(o);});
 m->definirNativo("copiar",[](const Args& a){ModuleUtils::quantidade(a,2,2,"assets.copiar");return Value::fromBoolean(jls::files::FileService::local().copy(ModuleUtils::texto(a,0,"assets.copiar"),ModuleUtils::texto(a,1,"assets.copiar"),false,false));});
 m->definirNativo("lerBytes",[](const Args& a){ModuleUtils::quantidade(a,1,1,"assets.lerBytes");auto raw=jls::files::FileService::local().readRaw(ModuleUtils::texto(a,0,"assets.lerBytes"));return Value::fromBytes(std::vector<std::uint8_t>(raw.begin(),raw.end()));});
 m->definirNativo("baixarImagem",[](const Args& a){
   ModuleUtils::quantidade(a,2,2,"assets.baixarImagem");
   auto url=ModuleUtils::texto(a,0,"assets.baixarImagem"),path=ModuleUtils::texto(a,1,"assets.baixarImagem");
   if(url.rfind("https://",0)!=0)throw std::runtime_error("AssetError: use HTTPS");
   auto service=jls::files::FileService::local();
   const auto ext=service.path(path,true).extension().u8string();
   if(ext!=".png"&&ext!=".jpg"&&ext!=".jpeg"&&ext!=".bmp")throw std::runtime_error("AssetError: destino PNG/JPEG/BMP");
   if(service.exists(path))throw std::runtime_error("AssetError: destino ja existe");
   HttpOpcoes opt;opt.somenteHttps=true;opt.redirects=false;opt.timeoutMs=15000;opt.maxResponseBytes=16*1024*1024;
   auto response=HttpClient::solicitar("GET",url,{},"",opt);
   if(!response.sucesso()||response.status<200||response.status>=300)throw std::runtime_error("AssetError: download falhou, HTTP "+std::to_string(response.status));
   const auto& data=response.corpo;
   bool png=data.size()>=8&&data.compare(0,8,"\x89PNG\r\n\x1a\n",8)==0;
   bool jpeg=data.size()>=3&&(unsigned char)data[0]==255&&(unsigned char)data[1]==216&&(unsigned char)data[2]==255;
   bool bmp=data.size()>=2&&data.compare(0,2,"BM")==0;
   if(!(ext==".png"?png:ext==".bmp"?bmp:jpeg))throw std::runtime_error("AssetError: assinatura da imagem incompatível");
   if(!service.create(path))throw std::runtime_error("AssetError: destino ja existe");
   try{service.atomicWrite(path,data);}catch(...){try{service.remove(path);}catch(...){}throw;}
   return Value::fromString(path);
 });
 m->definirAliasNativo("downloadImage","baixarImagem");
 m->definirNativo("fontes",[](const Args& a){ModuleUtils::quantidade(a,0,0,"assets.fontes");return strings({"Segoe UI","Arial","Consolas","Georgia","Inter","JetBrains Mono","system-ui","sans-serif","serif","monospace"});}); // supported recommendations, not installed-font detection
 m->definirAliasNativo("exists","existe");m->definirAliasNativo("copy","copiar");m->definirAliasNativo("readBytes","lerBytes");return m;}
inline std::unique_ptr<Module> motionModule(){auto m=std::make_unique<Module>("motion");
 static const std::map<std::string,std::string> effects={{"fadeIn","animate-fade-in"},{"slideUp","animate-slide-up"},{"spin","animate-spin"},{"pulse","animate-pulse"},{"float","animate-float"}};
 m->definirNativo("efeitos",[](const Args& a){ModuleUtils::quantidade(a,0,0,"motion.efeitos");std::vector<std::string> v;for(auto& e:effects)v.push_back(e.first);return strings(v);});
 m->definirNativo("classe",[](const Args& a){ModuleUtils::quantidade(a,1,1,"motion.classe");auto name=ModuleUtils::texto(a,0,"motion.classe");auto i=effects.find(name);if(i==effects.end())throw std::runtime_error("MotionError: efeito desconhecido");return Value::fromString(i->second);});
 m->definirAliasNativo("effects","efeitos");m->definirAliasNativo("className","classe");return m;}
inline std::unique_ptr<Module> vectorModule(){auto m=std::make_unique<Module>("vector");
 m->definirNativo("norma",[](const Args& a){ModuleUtils::quantidade(a,1,1,"vector.norma");return Value::fromNumber(norm(numeric(a[0])));});
 m->definirNativo("normalizar",[](const Args& a){ModuleUtils::quantidade(a,1,1,"vector.normalizar");auto v=numeric(a[0]);auto n=norm(v);if(n==0)throw std::runtime_error("VectorError: zero norm");for(auto& x:v)x/=n;return numbers(v);});
 m->definirNativo("cosseno",[](const Args& args){auto [a,b]=pair(args,"vector.cosseno");auto x=norm(a),y=norm(b);if(x==0||y==0)throw std::runtime_error("VectorError: zero norm");long double s=0;for(size_t i=0;i<a.size();++i)s+=(a[i]/x)*(b[i]/y);return Value::fromNumber(std::clamp(static_cast<double>(s),-1.,1.));});
 m->definirNativo("produto",[](const Args& args){auto [a,b]=pair(args,"vector.produto");long double s=0;for(size_t i=0;i<a.size();++i)s+=static_cast<long double>(a[i])*b[i];return Value::fromNumber(checked(static_cast<double>(s)));});
 m->definirNativo("distancia",[](const Args& args){auto [a,b]=pair(args,"vector.distancia");for(size_t i=0;i<a.size();++i)a[i]-=b[i];return Value::fromNumber(norm(a));});
 m->definirNativo("somar",[](const Args& args){auto [a,b]=pair(args,"vector.somar");for(size_t i=0;i<a.size();++i)a[i]+=b[i];return numbers(a);});
 m->definirNativo("subtrair",[](const Args& args){auto [a,b]=pair(args,"vector.subtrair");for(size_t i=0;i<a.size();++i)a[i]-=b[i];return numbers(a);});
 m->definirNativo("escalar",[](const Args& args){ModuleUtils::quantidade(args,2,2,"vector.escalar");auto a=numeric(args[0]);auto f=ModuleUtils::numero(args,1,"vector.escalar");for(auto& x:a)x*=f;return numbers(a);});
 m->definirNativo("softmax",[](const Args& a){ModuleUtils::quantidade(a,1,1,"vector.softmax");auto v=numeric(a[0]);auto max=*std::max_element(v.begin(),v.end());long double s=0;for(auto& x:v){x=std::exp(x-max);s+=x;}for(auto& x:v)x/=s;return numbers(v);});
 m->definirNativo("relu",[](const Args& a){ModuleUtils::quantidade(a,1,1,"vector.relu");auto v=numeric(a[0]);for(auto& x:v)x=std::max(0.,x);return numbers(v);});
 m->definirNativo("sigmoid",[](const Args& a){ModuleUtils::quantidade(a,1,1,"vector.sigmoid");auto v=numeric(a[0]);for(auto& x:v){if(x>=0)x=1/(1+std::exp(-x));else {auto z=std::exp(x);x=z/(1+z);}}return numbers(v);});
 m->definirAliasNativo("norm","norma");m->definirAliasNativo("normalize","normalizar");m->definirAliasNativo("cosine","cosseno");m->definirAliasNativo("dot","produto");m->definirAliasNativo("distance","distancia");m->definirAliasNativo("add","somar");m->definirAliasNativo("subtract","subtrair");m->definirAliasNativo("scale","escalar");return m;}
}
