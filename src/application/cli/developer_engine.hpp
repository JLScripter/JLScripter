#pragma once
#include "application/cli/command_router.hpp"
#include "tooling/package/package_metadata.hpp"
#include "tooling/package/package_artifact.hpp"
#include "network/http/client/http_client.hpp"
#include <filesystem>
#include "std/universal/visual.hpp"
#include "std/style/style_schema.hpp"
#include "std/ui/ui_schema.hpp"
#include <iostream>
#include <fstream>
#include <map>
#include <sstream>
#include <algorithm>
#include <stdexcept>
namespace jls::developer {
namespace fs = std::filesystem;
using Args = std::vector<std::string>;
inline std::string safe(std::string s) { for(auto& c:s) if(static_cast<unsigned char>(c)<32 || c==127) c=' '; return s; }
inline bool excluded(const fs::path& p) { auto n=p.filename().u8string(); return n==".git"||n=="node_modules"||n=="build"||n=="dist"||n==".venv"||n==".jls"||n=="__pycache__"||n==".artifacts"||n==".cache"||n=="disc"; }
inline std::vector<fs::path> scan(const fs::path& root) {
 std::vector<fs::path> files; if(fs::is_symlink(root)) throw std::runtime_error("Symlink root not supported");
 if(fs::is_regular_file(root)) return {root};
 if(!fs::is_directory(root)) throw std::runtime_error("Directory not found");
 std::size_t visited=0;
 for(fs::recursive_directory_iterator i(root),end;i!=end;++i) {
 if(++visited>100000) throw std::runtime_error("Scan limit: 100000 entries");
 if(i->is_symlink()||excluded(i->path())) {i.disable_recursion_pending();continue;}
 if(i->is_regular_file()) files.push_back(i->path());
 } std::sort(files.begin(),files.end());return files;
}
inline int execute(const Args& a) {
 using namespace jls::packages;
 const auto cmd=a.at(0); Args p; bool json=false;
 for(std::size_t i=1;i<a.size();++i) {if(a[i]=="--json")json=true;else if(a[i].rfind("--",0)==0)throw std::runtime_error("Unknown option: "+a[i]);else p.push_back(a[i]);}
 if(cmd=="icons"||cmd=="wind"||cmd=="css-properties"||cmd=="html-elements"||cmd=="fonts") {
 if(p.size()>1)throw std::runtime_error("Expected at most one search term");
 std::vector<std::string> items;
 if(cmd=="icons")for(const auto& e:jls::universal::icons())items.push_back(e.first);
 else if(cmd=="wind")for(const auto& e:jls::universal::utilities())items.push_back(e.first);
 else if(cmd=="css-properties")for(const auto& e:StyleSchema::propertiesForContext("ui"))items.push_back(e.name);
 else if(cmd=="html-elements")items=UIElements::names();
 else items={"Segoe UI","Arial","Consolas","Georgia","Inter","JetBrains Mono","system-ui","sans-serif","serif","monospace"};
 bool first=true;if(json)std::cout<<"[";for(const auto& item:items){if(!p.empty()&&item.find(p[0])==std::string::npos)continue;if(json){if(!first)std::cout<<",";std::cout<<quote(item);}else std::cout<<item<<'\n';first=false;}if(json)std::cout<<"]\n";return 0;
 }
 if(cmd=="wind-css") {if(json||p.size()!=1)throw std::runtime_error("wind-css <classes>");std::cout<<jls::universal::utilityCss(p[0])<<'\n';return 0;}
 if(cmd=="detect"||cmd=="stats"||cmd=="files") {
 if(p.size()>1)throw std::runtime_error("Expected at most one path");
 auto root=p.empty()?fs::current_path():fs::u8path(p[0]); auto files=scan(root);std::map<std::string,std::size_t> counts;std::uintmax_t bytes=0;
 for(auto& f:files){++counts[f.extension().u8string()];bytes+=fs::file_size(f);}
 if(cmd=="files") {if(json)std::cout<<"[";bool first=true;for(auto& f:files){if(json){if(!first)std::cout<<",";std::cout<<quote(f.u8string());}else std::cout<<safe(f.u8string())<<'\n';first=false;}if(json)std::cout<<"]\n";return 0;}
 std::map<std::string,std::string> markers={{"CMakeLists.txt","CMake"},{"package.json","JavaScript/TypeScript"},{"pyproject.toml","Python"},{"requirements.txt","Python"},{"Cargo.toml","Rust"},{"go.mod","Go"},{"jls.json","JLScript"}};
 if(json){std::cout<<"{\"files\":"<<files.size()<<",\"bytes\":"<<bytes<<",\"extensions\":{";bool first=true;for(auto& e:counts){if(!first)std::cout<<",";std::cout<<quote(e.first)<<":"<<e.second;first=false;}std::cout<<"},\"markers\":[";first=true;for(auto& f:files){auto m=markers.find(f.filename().u8string());if(m==markers.end())continue;if(!first)std::cout<<",";std::cout<<"{\"file\":"<<quote(f.u8string())<<",\"technology\":"<<quote(m->second)<<"}";first=false;}std::cout<<"]}\n";}
 else {std::cout<<"Files / Arquivos: "<<files.size()<<" | Bytes: "<<bytes<<'\n';for(auto& e:counts)std::cout<<safe(e.first)<<": "<<e.second<<'\n';for(auto& f:files){auto m=markers.find(f.filename().u8string());if(m!=markers.end())std::cout<<m->second<<": "<<safe(f.u8string())<<'\n';}}return 0;
 }
 if(cmd=="grep") {if(json||p.size()!=2||p[0].empty())throw std::runtime_error("grep <literal> <path>");std::size_t hits=0;for(auto& f:scan(fs::u8path(p[1]))){if(fs::is_directory(fs::u8path(p[1])) && (f.filename().u8string().rfind(".env",0)==0 || f.extension()==".pem" || f.extension()==".key"))continue;if(fs::file_size(f)>4*1024*1024)continue;auto s=readText(f);if(s.find('\0')!=std::string::npos)continue;std::istringstream in(s);std::string line;std::size_t n=0;while(std::getline(in,line)){++n;if(line.find(p[0])!=std::string::npos){std::cout<<safe(f.u8string())<<':'<<n<<": "<<safe(line.substr(0,500))<<'\n';if(++hits>=10000)throw std::runtime_error("Match limit reached");}}}return hits?0:1;}
 if(cmd=="hash") {if(json||p.size()!=1)throw std::runtime_error("hash <file>");std::cout<<sha256File(fs::u8path(p[0]))<<'\n';return 0;}
 if(cmd=="json") {if(json||p.size()!=1)throw std::runtime_error("json <file>");JsonDocument doc(readText(fs::u8path(p[0])));std::cout<<doc.value.toJson()<<'\n';return 0;}
 if(cmd=="http") {if(json||p.size()!=1||p[0].rfind("https://",0)!=0)throw std::runtime_error("http <https-url>");HttpOpcoes opt;opt.somenteHttps=true;opt.redirects=false;opt.timeoutMs=15000;opt.maxResponseBytes=4*1024*1024;auto r=HttpClient::solicitar("GET",p[0],{},"",opt);if(!r.sucesso())throw std::runtime_error(safe(r.erro));std::cerr<<"HTTP "<<r.status<<" | "<<r.tempoMs<<" ms\n";std::cout<<safe(r.corpo)<<'\n';return r.status>=200&&r.status<300?0:1;}
 throw std::runtime_error("Unknown developer command");
}
inline void registerCommands(CommandRouter& r) {
 for(auto c:std::vector<CliCommand>{{"icons",{"icones"},"Search local SVG icons",execute},{"wind",{"classes-css"},"List utility CSS classes",execute},{"css-properties",{"propriedades-css"},"List supported style schema names",execute},{"html-elements",{"elementos-html"},"List UI schema elements (includes capability-gated elements)",execute},{"fonts",{"fontes"},"List suggested font families (not installed-font inventory)",execute},{"wind-css",{},"Generate CSS from utility classes",execute}}){auto name=c.name;r.add(std::move(c));r.describe(name,"Developer",name+(name=="wind-css"?" <classes>":" [search] [--json]"));}

 for(auto c:std::vector<CliCommand>{{"detect",{"detectar"},"Detect project markers / Detecta tecnologias",execute},{"stats",{"estatisticas"},"Count files and bytes / Estatisticas",execute},{"files",{"arquivos"},"List files / Lista arquivos",execute},{"grep",{"procurar"},"Literal search / Pesquisa literal",execute},{"hash",{},"SHA-256 file digest",execute},{"json",{},"Parse JSON / Valida JSON",execute},{"http",{},"HTTPS GET request / Consulta HTTPS",execute}}){auto name=c.name;r.add(std::move(c));r.describe(name,"Developer",name+(name=="grep"?" <literal> <path>":name=="http"?" <https-url>":name=="hash"||name=="json"?" <file>":" [path] [--json]"));}
}
}
