#pragma once
#include "network/http/client/http_client.hpp"
#include "std/json/json_parser.hpp"
#include "std/json/json_format.hpp"
#include <regex>
#include <iostream>
#include <stdexcept>
namespace JlsExternalPackages {
// Read-only registry metadata. Does not install code or run lifecycle scripts.
inline std::string url(const std::string& spec) {
    if(spec.size()>220) throw std::runtime_error("PackageInfo: nome muito longo");
    auto colon=spec.find(':');
    if(colon==std::string::npos) throw std::runtime_error("Use npm:nome, pip:nome ou github:owner/repo");
    const auto kind=spec.substr(0,colon), name=spec.substr(colon+1);
    if(kind=="npm" && std::regex_match(name,std::regex("^(@[a-z0-9_-][a-z0-9_.-]*/)?[a-z0-9_-][a-z0-9_.-]*$"))) {
        std::string escaped;for(char c:name)escaped+=c=='/'?"%2F":c=='@'?"%40":std::string(1,c);
        return "https://registry.npmjs.org/"+escaped+"/latest";
    }
    if(kind=="pip" && std::regex_match(name,std::regex("^[A-Za-z0-9][A-Za-z0-9_.-]*$"))) return "https://pypi.org/pypi/"+name+"/json";
    if(kind=="github" && std::regex_match(name,std::regex("^[A-Za-z0-9][A-Za-z0-9-]*/[A-Za-z0-9_-][A-Za-z0-9_.-]*$"))) return "https://api.github.com/repos/"+name;
    throw std::runtime_error("PackageInfo: identificador invalido");
}
inline int run(const std::vector<std::string>& args) {
    if(args.size()!=2) { std::cout<<"jls package-info <npm:nome|pip:nome|github:owner/repo>\n";return 2; }
    HttpOpcoes opt;opt.somenteHttps=true;opt.redirects=false;opt.timeoutMs=15000;opt.maxResponseBytes=4*1024*1024;opt.userAgent="JLScript-PackageInfo";
    auto result=HttpClient::solicitar("GET",url(args[1]),{{"Accept","application/json"}},"",opt);
    if(!result.sucesso()||result.status<200||result.status>=300) {std::cerr<<"PackageInfo: consulta falhou (HTTP "<<result.status<<")\n";return 1;}
    std::cout<<JsonFormat::stringify(jsonParsear(result.corpo),true,4)<<'\n';return 0;
}
}
