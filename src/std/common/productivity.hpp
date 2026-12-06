#pragma once
// Local, deterministic building blocks for AI, automation and HTTP clients.
// One contract table drives runtime registration and inspector metadata.
#include "runtime/core/module.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include "diagnostics/runtime_error.hpp"
#include "std/json/json_parser.hpp"
#include "runtime/text/utf8.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>
#include <optional>
#include <functional>

namespace jls::productivity {
using T = ValueType;
using Args = std::vector<Value>;
using Handler = std::function<Value(const Args&)>;
inline Value list(Args a = {}) { auto p=std::make_shared<List>(); p->valores=std::move(a); return Value::fromOwnedLista(std::move(p)); }
inline Value object() { return Value::fromOwnedObject(std::make_shared<Object>()); }
[[noreturn]] inline void fail(const std::string& fn, const std::string& message, const std::string& param = {}) {
    throw JLRuntimeError(JLErrorCode::ARGUMENT,message,fn,param);
}
inline const Args& items(const Value& v, const std::string& fn) {
    if(v.tipo!=T::LISTA || !v.lista) fail(fn,"Esperada uma lista.");
    return v.lista->valores;
}
inline double finite(const Value& v,const std::string& fn) {
    if(v.tipo!=T::NUMBER || !std::isfinite(v.numero)) fail(fn,"Esperado numero finito.");
    return v.numero;
}
inline double checked(long double x,const std::string& fn) {
    if(!std::isfinite(x) || std::abs(x)>std::numeric_limits<double>::max()) fail(fn,"Resultado fora do intervalo numerico.");
    return static_cast<double>(x);
}
inline std::size_t integer(const Value& v,std::size_t low,std::size_t high,const std::string& fn) {
    auto n=finite(v,fn); if(n<static_cast<double>(low)||n>static_cast<double>(high)||std::floor(n)!=n) fail(fn,"Inteiro fora do intervalo permitido."); return static_cast<std::size_t>(n);
}
inline std::vector<double> vector(const Value& v,const std::string& fn) {
    const auto& a=items(v,fn); if(a.empty()||a.size()>65536)fail(fn,"Vetor deve conter de 1 a 65536 numeros.");
    std::vector<double> out; out.reserve(a.size()); for(const auto& x:a)out.push_back(finite(x,fn));return out;
}
inline std::vector<double> unit(std::vector<double> v,const std::string& fn) {
    double scale=0;for(double x:v)scale=std::max(scale,std::abs(x));
    if(scale==0)fail(fn,"Vetor nulo nao possui direcao.");
    long double sum=0;for(double& x:v){x/=scale;sum+=static_cast<long double>(x)*x;}
    const auto norm=std::sqrt(sum);for(double& x:v)x=static_cast<double>(x/norm);return v;
}
inline double cosine(const std::vector<double>& a,const std::vector<double>& b,const std::string& fn) {
    if(a.size()!=b.size())fail(fn,"Vetores precisam ter a mesma dimensao.");
    long double dot=0;for(std::size_t i=0;i<a.size();++i)dot+=static_cast<long double>(a[i])*b[i];
    return std::clamp(static_cast<double>(dot),-1.0,1.0);
}
inline std::string encode(const std::string& s) {
    constexpr char hex[]="0123456789ABCDEF";std::string out;
    for(unsigned char c:s){if((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-'||c=='.'||c=='_'||c=='~')out+=static_cast<char>(c);else{out+='%';out+=hex[c>>4];out+=hex[c&15];}}
    return out;
}
inline int hex(char c){if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;if(c>='A'&&c<='F')return c-'A'+10;return -1;}
inline std::string decode(const std::string& s) {
    std::string out;for(std::size_t i=0;i<s.size();++i){if(s[i]!='%'){out+=s[i];continue;}if(i+2>=s.size()||hex(s[i+1])<0||hex(s[i+2])<0)fail("api.decodificarUrl","Escape percentual invalido.","texto");out+=static_cast<char>(hex(s[i+1])*16+hex(s[i+2]));i+=2;}return out;
}
inline std::string query(const Value& fields) {
    const std::string fn="api.queryString";
    if(fields.tipo!=T::OBJECT||!fields.objeto)fail(fn,"Esperado objeto de parametros.");
    std::string result;
    auto add=[&](const std::string& k,const Value& v){
        if(v.tipo!=T::STRING&&v.tipo!=T::NUMBER&&v.tipo!=T::BOOLEAN&&v.tipo!=T::NULL_VALUE)fail(fn,"Valor de query deve ser texto, numero, booleano ou null.",k);
        if(v.tipo==T::NUMBER)finite(v,fn);
        auto raw=v.tipo==T::NULL_VALUE?std::string{}:v.toString();
        if(k.size()>16384||raw.size()>16384)fail(fn,"Parametro excede 16 KiB.",k);
        if(!result.empty())result+='&';
        result+=encode(k)+'='+encode(raw);
        if(result.size()>16384)fail(fn,"Query excede 16 KiB.");
    };
    for(const auto& k:fields.objeto->ordem()){auto v=fields.objeto->obter(k);if(v.tipo==T::LISTA){for(const auto& x:items(v,fn))add(k,x);}else add(k,v);}
    return result;
}
// RFC 6901-style pointer, exact keys, zero-based array indices; missing is distinct from null.
inline std::optional<Value> pointer(Value root,const std::string& path) {
    const std::string fn="json.ponteiro";if(path.empty())return root;if(path.front()!='/')fail(fn,"Ponteiro deve ser vazio ou iniciar com '/'.","caminho");
    if(path.size()>65536)fail(fn,"Ponteiro excede 64 KiB.");
    std::vector<std::string> parts;std::size_t start=1;
    for(;;){auto end=path.find('/',start);auto raw=path.substr(start,end==std::string::npos?end:end-start);std::string key;
        for(std::size_t i=0;i<raw.size();++i){if(raw[i]!='~'){key+=raw[i];continue;}if(i+1==raw.size()||(raw[i+1]!='0'&&raw[i+1]!='1'))fail(fn,"Escape invalido: use ~0 ou ~1.","caminho");key+=raw[++i]=='0'?'~':'/';}
        parts.push_back(std::move(key));if(parts.size()>128)fail(fn,"Ponteiro excede 128 niveis.");if(end==std::string::npos)break;start=end+1;
    }
    for(const auto& key:parts){if(root.tipo==T::OBJECT&&root.objeto){if(!root.objeto->existe(key))return {};root=root.objeto->obter(key);}
        else if(root.tipo==T::LISTA&&root.lista){if(key.empty()||(key.size()>1&&key[0]=='0'))return {};std::size_t n=0;for(char c:key){if(c<'0'||c>'9'||n>(std::numeric_limits<std::size_t>::max()-static_cast<unsigned>(c-'0'))/10)return {};n=n*10+static_cast<unsigned>(c-'0');}if(n>=root.lista->valores.size())return {};Value child=root.lista->valores[n];root=std::move(child);}
        else return {};}
    return root;
}
inline void validateJson(const Value& value,unsigned depth=0){
    const std::string fn="json.textoLinhas";
    if(depth>=128)fail(fn,"Estrutura ciclica ou acima de 128 niveis.");
    if(value.tipo==T::NULL_VALUE||value.tipo==T::BOOLEAN)return;
    if(value.tipo==T::NUMBER){finite(value,fn);return;}
    if(value.tipo==T::STRING){if(!jls::utf8::valid(value.texto))fail(fn,"Texto exige UTF-8 valido.");return;}
    if(value.tipo==T::LISTA&&value.lista){for(const auto& child:value.lista->valores)validateJson(child,depth+1);return;}
    if(value.tipo==T::OBJECT&&value.objeto){for(const auto& item:value.objeto->itens()){if(!jls::utf8::valid(item.first))fail(fn,"Chave exige UTF-8 valido.");validateJson(item.second,depth+1);}return;}
    fail(fn,"JSON Lines aceita somente valores JSON; converta outros tipos explicitamente.");
}
struct Entry {std::string module;FunctionSpec spec;Handler run;};
inline Entry entry(std::string module,std::string pt,std::string en,std::vector<ParameterSpec> params,T result,std::string doc,Handler run) {
    FunctionSpec s;s.name=std::move(pt);s.aliases={std::move(en)};s.parameters=std::move(params);if(result!=T::VOID)s.returns.types={result};s.documentation=std::move(doc);return {std::move(module),std::move(s),std::move(run)};
}
inline const std::vector<Entry>& contracts(){
    static const std::vector<Entry> all={
        entry("api","codificarUrl","encodeUrl",{{"texto",{T::STRING}}},T::STRING,"Codifica componente de URL em bytes percentuais.",[](const Args&a){if(a[0].texto.size()>16384)fail("api.codificarUrl","Texto excede 16 KiB.");return Value::fromString(encode(a[0].texto));}),
        entry("api","decodificarUrl","decodeUrl",{{"texto",{T::STRING}}},T::STRING,"Decodifica componente percentual; nao converte + em espaco.",[](const Args&a){if(a[0].texto.size()>65536)fail("api.decodificarUrl","Texto excede 64 KiB.");return Value::fromString(decode(a[0].texto));}),
        entry("api","queryString","queryParams",{{"parametros",{T::OBJECT}}},T::STRING,"Gera query sem ?; listas geram chaves repetidas.",[](const Args&a){return Value::fromString(query(a[0]));}),
        entry("json","ponteiro","pointer",{{"dados"},{"caminho",{T::STRING}}},T::VOID,"Le JSON Pointer; caminho ausente gera erro.",[](const Args&a){auto v=pointer(a[0],a[1].texto);if(!v)fail("json.ponteiro","Caminho JSON inexistente.","caminho");return *v;}),
        entry("json","temPonteiro","hasPointer",{{"dados"},{"caminho",{T::STRING}}},T::BOOLEAN,"Distingue chave ausente de valor null.",[](const Args&a){return Value::fromBoolean(pointer(a[0],a[1].texto).has_value());}),
        entry("json","lerLinhas","parseLines",{{"texto",{T::STRING}}},T::LISTA,"Interpreta JSON Lines; ignora linhas vazias e informa a linha invalida.",[](const Args&a){const auto& text=a[0].texto;if(text.size()>8*1024*1024)fail("json.lerLinhas","Limite de 8 MiB.");std::istringstream in(text);std::string line;Args out;std::size_t n=0;while(std::getline(in,line)){++n;if(line.find_first_not_of(" \t\r")==std::string::npos)continue;if(out.size()>=50000)fail("json.lerLinhas","Limite de 50000 registros.");try{out.push_back(jsonParsear(line));}catch(const std::exception&e){JLRuntimeError err(JLErrorCode::ARGUMENT,"JSON Lines: linha "+std::to_string(n)+": "+e.what(),"json.lerLinhas","texto");err.sourceLine=static_cast<int>(n);throw err;}}return list(std::move(out));}),
        entry("json","textoLinhas","stringifyLines",{{"dados",{T::LISTA}}},T::STRING,"Serializa valores como JSON Lines; uma linha por registro.",[](const Args&a){const std::string fn="json.textoLinhas";const auto& rows=items(a[0],fn);if(rows.size()>50000)fail("json.textoLinhas","Limite de 50000 registros.");std::string out;for(const auto& row:rows){validateJson(row);auto line=jsonStringificar(row);if(line.size()>=8*1024*1024||out.size()>8*1024*1024-line.size()-1)fail("json.textoLinhas","Limite de 8 MiB.");out+=line;out+='\n';}return Value::fromString(out);}),
        entry("ia","normalizarVetor","normalizeVector",{{"vetor",{T::LISTA}}},T::LISTA,"Normaliza vetor pela norma L2, sem modelo externo.",[](const Args&a){Args out;for(double x:unit(vector(a[0],"ia.normalizarVetor"),"ia.normalizarVetor"))out.push_back(Value::fromNumber(x));return list(std::move(out));}),
        entry("ia","similaridade","cosineSimilarity",{{"a",{T::LISTA}},{"b",{T::LISTA}}},T::NUMBER,"Similaridade cosseno de vetores numericos; rejeita vetores nulos.",[](const Args&a){const std::string fn="ia.similaridade";return Value::fromNumber(cosine(unit(vector(a[0],fn),fn),unit(vector(a[1],fn),fn),fn));}),
        entry("ia","buscarVetores","searchVectors",{{"consulta",{T::LISTA}},{"vetores",{T::LISTA}},{"limite",{T::NUMBER}}},T::LISTA,"Busca exata por cosseno, retorna indice e similaridade em ordem decrescente.",[](const Args&a){const std::string fn="ia.buscarVetores";auto q=unit(vector(a[0],fn),fn);const auto& rows=items(a[1],fn);if(rows.size()>50000||rows.size()>2000000/q.size())fail(fn,"Busca excede 2 milhoes de componentes.");auto k=integer(a[2],1,50000,fn);std::vector<std::pair<std::size_t,double>> scores;for(std::size_t i=0;i<rows.size();++i)scores.emplace_back(i,cosine(q,unit(vector(rows[i],fn),fn),fn));std::stable_sort(scores.begin(),scores.end(),[](const auto&x,const auto&y){return x.second>y.second;});Args out;for(std::size_t i=0;i<std::min(k,scores.size());++i){auto row=object();row.objeto->definir("indice",Value::fromNumber(scores[i].first));row.objeto->definir("similaridade",Value::fromNumber(scores[i].second));out.push_back(row);}return list(std::move(out));}),
        entry("ia","treinarLinear","fitLinear",{{"x",{T::LISTA}},{"y",{T::LISTA}}},T::OBJECT,"Ajusta regressao linear simples por minimos quadrados: y = peso*x + vies.",[](const Args&a){const std::string fn="ia.treinarLinear";auto x=vector(a[0],fn),y=vector(a[1],fn);if(x.size()!=y.size()||x.size()<2)fail(fn,"Esperados pelo menos dois pares x/y.");long double mx=0,my=0,sxx=0,sxy=0;for(std::size_t i=0;i<x.size();++i){long double dx=static_cast<long double>(x[i])-mx,dy=static_cast<long double>(y[i])-my;mx+=dx/(i+1);my+=dy/(i+1);sxx+=dx*(static_cast<long double>(x[i])-mx);sxy+=dx*(static_cast<long double>(y[i])-my);}if(!std::isfinite(sxx)||!std::isfinite(sxy)||sxx<=0)fail(fn,"Variancia de x nula ou fora do intervalo.");auto w=sxy/sxx,b=my-w*mx;auto result=object();result.objeto->definir("peso",Value::fromNumber(checked(w,fn)));result.objeto->definir("vies",Value::fromNumber(checked(b,fn)));result.objeto->definir("amostras",Value::fromNumber(x.size()));return result;}),
        entry("ia","preverLinear","predictLinear",{{"modelo",{T::OBJECT}},{"x",{T::NUMBER}}},T::NUMBER,"Calcula previsao com modelo de ia.treinarLinear.",[](const Args&a){const std::string fn="ia.preverLinear";auto* m=a[0].objeto;if(!m||!m->existe("peso")||!m->existe("vies"))fail(fn,"Modelo exige peso e vies.");return Value::fromNumber(checked(static_cast<long double>(finite(m->obter("peso"),fn))*finite(a[1],fn)+finite(m->obter("vies"),fn),fn));})
    };return all;
}
inline void registerModule(Module& m,const std::string& name){for(const auto& e:contracts())if(e.module==name)m.definirNativo(e.spec,e.run);}
}
