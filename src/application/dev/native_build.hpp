#pragma once
#include "platform/external_process.hpp"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <future>
#include <functional>
#include <thread>
#include <unordered_map>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <vector>
#include <cstdint>
#include <iomanip>
#include <cctype>
#include <regex>
#include <cstdlib>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <unistd.h>
#include <sys/ioctl.h>
#endif

namespace NativeBuild {
namespace fs=std::filesystem;
using Strings=std::vector<std::string>;
inline void require(bool condition,const std::string& message){if(!condition)throw std::runtime_error(message);}
inline std::string decode(const std::string& s){if(s=="-")return {};require(s.size()%2==0,"Plano invalido: hex");std::string out;auto nib=[](char c){if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;throw std::runtime_error("Plano invalido: hex");};for(size_t i=0;i<s.size();i+=2)out+=static_cast<char>(16*nib(s[i])+nib(s[i+1]));require(out.find('\0')==std::string::npos,"Plano invalido: NUL");return out;}
inline std::string utilityCommand(const std::string& operation, const Strings& args)
{
    const char hex[] = "0123456789abcdef";
    std::string command = "@jls-native " + operation;
    for (const auto& arg : args) {
        command += ' ';
        if (arg.empty())
            command += '-';
        for (unsigned char byte : arg) {
            command += hex[byte >> 4];
            command += hex[byte & 15];
        }
    }
    return command;
}
inline fs::path normal(const fs::path& base,const std::string& value){return (base/fs::u8path(value)).lexically_normal();}
inline std::string key(const fs::path& p){auto s=p.generic_u8string();
#ifdef _WIN32
 for(auto& c:s)if(static_cast<unsigned char>(c)<128)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
#endif
 return s;}
struct Task{std::string rule,command;bool reuse=false;Strings out,in,order,dep,virtualOut;std::string depfile;};
struct Plan{fs::path root,build,file;std::string target;Strings source,config;std::vector<Task> tasks;std::function<void(Plan&)> prepare;fs::path toolchainBin;};
inline Plan load(const fs::path& file){Plan p;p.file=file;std::ifstream in(file);std::string line;require(bool(std::getline(in,line))&&line=="JLS_NATIVE_BUILD_V2","Plano ausente/invalido. Importe o build existente primeiro.");Task* t=nullptr;while(std::getline(in,line)){std::istringstream row(line);std::string tag,v;row>>tag;Strings args;while(row>>v)args.push_back(decode(v));auto one=[&](){require(args.size()==1,"Campo invalido: "+tag);return args[0];};if(tag=="ROOT")p.root=fs::u8path(one());else if(tag=="BUILD")p.build=fs::u8path(one());else if(tag=="TARGET")p.target=one();else if(tag=="SOURCE")p.source.push_back(one());else if(tag=="CONFIG")p.config.push_back(one());else if(tag=="TASK"){require(!t&&args.size()==3,"TASK invalida");p.tasks.push_back({args[0],args[1],args[2]=="yes",{},{},{},{},{},{}});t=&p.tasks.back();}else if(tag=="END"){require(t&&!t->out.empty()&&args.empty(),"END invalido");t=nullptr;}else{require(t!=nullptr,"Campo fora de TASK: "+tag);if(tag=="OUT")t->out.push_back(one());else if(tag=="IN")t->in.push_back(one());else if(tag=="ORDER")t->order.push_back(one());else if(tag=="DEP")t->dep.push_back(one());else if(tag=="DEPFILE")t->depfile=one();else if(tag=="VIRTUAL")t->virtualOut.push_back(one());else throw std::runtime_error("Campo desconhecido: "+tag);}}require(!t&&!p.tasks.empty()&&p.root.is_absolute()&&p.build.is_absolute()&&!p.target.empty(),"Plano incompleto");require(key(p.root)==key(file.parent_path()),"Plano pertence a outro checkout");return p;}
inline bool sourceFile(const fs::path& p){auto e=p.extension().string();for(auto&c:e)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));return e==".cpp"||e==".c"||e==".cc"||e==".cxx"||e==".rc";}
inline bool headerFile(const fs::path& p){const auto e=p.extension().string();return e==".hpp"||e==".h"||e==".hh"||e==".hxx"||e==".inl"||e==".ipp"||e==".tpp"||e==".inc";}
inline void collect(const fs::path& root,const fs::path& folder,Strings& sources,std::vector<fs::path>& headers){if(!fs::is_directory(folder))return;for(const auto& e:fs::recursive_directory_iterator(folder)){if(!e.is_regular_file())continue;if(sourceFile(e.path())&&folder==root/"src")sources.push_back(e.path().lexically_relative(root).generic_u8string());if(headerFile(e.path()))headers.push_back(e.path());}}
struct Hash{uint64_t n=14695981039346656037ull;void addBytes(const char* data,size_t size){for(size_t i=0;i<size;++i){n^=static_cast<unsigned char>(data[i]);n*=1099511628211ull;}n^=255;n*=1099511628211ull;}void add(const std::string&s){addBytes(s.data(),s.size());}std::string str()const{std::ostringstream s;s<<std::hex<<n;return s.str();}};
inline std::string read(const fs::path&p){std::ifstream f(p,std::ios::binary);return f?std::string(std::istreambuf_iterator<char>(f),{}):std::string();}
inline void write(const fs::path&p,const std::string&s){std::ofstream f(p,std::ios::binary|std::ios::trunc);f<<s;f.close();require(bool(f),"Falha gravando "+p.u8string());}
inline std::string fingerprint(const fs::path&p,bool content){if(!fs::is_regular_file(p))return "missing";Hash h;h.add(std::to_string(fs::file_size(p)));h.add(std::to_string(fs::last_write_time(p).time_since_epoch().count()));if(content){std::ifstream f(p,std::ios::binary);require(bool(f),"Nao foi possivel ler "+p.u8string());char data[8192];while(f){f.read(data,sizeof(data));h.addBytes(data,static_cast<size_t>(f.gcount()));}require(f.eof(),"Erro lendo "+p.u8string());}return h.str();}
inline fs::path locate(){auto p=fs::current_path();while(true){if(fs::is_regular_file(p/"jls-native-build.plan"))return p/"jls-native-build.plan";if(p==p.root_path())break;p=p.parent_path();}throw std::runtime_error("jls-native-build.plan ausente. Rode tools/import_native_build.py na raiz do checkout.");}
struct Scope{fs::path old=fs::current_path();explicit Scope(const fs::path&p){fs::current_path(p);}~Scope(){std::error_code ec;fs::current_path(old,ec);}};
class ToolchainSearchPath
{
public:
    explicit ToolchainSearchPath(const fs::path& directory)
    {
#ifdef _WIN32
        if (directory.empty())
            return;
        const auto count = GetEnvironmentVariableW(L"PATH", nullptr, 0);
        if (count) {
            previous.resize(count);
            const auto readCount = GetEnvironmentVariableW(L"PATH", previous.data(), count);
            require(readCount < count, "PATH mudou durante a preparacao do build");
            previous.resize(readCount);
        }
        const auto path = directory.wstring() + L";" + previous;
        require(SetEnvironmentVariableW(L"PATH", path.c_str()) != 0, "Falha preparando PATH da toolchain");
        changed = true;
#else
        (void)directory;
#endif
    }
    ~ToolchainSearchPath()
    {
#ifdef _WIN32
        if (changed && !SetEnvironmentVariableW(L"PATH", previous.empty() ? nullptr : previous.c_str()))
            std::cerr << "[BUILD] Falha restaurando PATH da toolchain\n";
#endif
    }
    ToolchainSearchPath(const ToolchainSearchPath&) = delete;
    ToolchainSearchPath& operator=(const ToolchainSearchPath&) = delete;
private:
#ifdef _WIN32
    std::wstring previous;
    bool changed = false;
#endif
};
struct Lock
{
    fs::path path;
    explicit Lock(fs::path location, bool processLock = false) : path(std::move(location))
    {
#ifdef _WIN32
        if (processLock) {
            path += ".file";
            handle = CreateFileW(path.c_str(), GENERIC_READ | DELETE, 0, nullptr, OPEN_ALWAYS,
                                 FILE_FLAG_DELETE_ON_CLOSE | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
            require(handle != INVALID_HANDLE_VALUE, "Nao foi possivel adquirir o lock do build: " + path.u8string() +
                                                   " (Windows " + std::to_string(GetLastError()) + ")");
            return;
        }
#else
        (void)processLock;
#endif
        require(fs::create_directory(path), "Build em andamento ou lock anterior: " + path.u8string());
    }
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;
    ~Lock()
    {
#ifdef _WIN32
        if (handle != INVALID_HANDLE_VALUE) {
            CloseHandle(handle);
            return;
        }
#endif
        std::error_code error;
        fs::remove(path, error);
    }
private:
#ifdef _WIN32
    HANDLE handle = INVALID_HANDLE_VALUE;
#endif
};
inline bool compilerTask(const Task&t){return t.rule.find("COMPILER")!=std::string::npos||t.command.find(" -c ")!=std::string::npos;}
inline bool virtualOutput(const Task&t,const std::string&x){return std::find(t.virtualOut.begin(),t.virtualOut.end(),x)!=t.virtualOut.end();}
// GCC depfiles: make-style continuations and escaped spaces, with Windows drive letters preserved.
inline Strings depfilePaths(const fs::path&p){auto s=read(p);if(s.empty())return {};size_t split=std::string::npos;for(size_t i=0;i+1<s.size();++i)if(s[i]==':'&&std::isspace(static_cast<unsigned char>(s[i+1]))){split=i+1;break;}if(split==std::string::npos)return {};Strings out;std::string word;for(size_t i=split;i<s.size();++i){char c=s[i];if(c=='\\'&&i+1<s.size()){char n=s[i+1];if(n=='\r'&&i+2<s.size()&&s[i+2]=='\n'){i+=2;continue;}if(n=='\n'){++i;continue;}if(n==' '||n=='#'||n=='\\'){word+=n;++i;continue;}}if(c=='$'&&i+1<s.size()&&s[i+1]=='$'){word+='$';++i;continue;}if(std::isspace(static_cast<unsigned char>(c))){if(!word.empty()){out.push_back(word);word.clear();}}else word+=c;}if(!word.empty())out.push_back(word);return out;}
inline bool cmakeCommand(const std::string& s){auto c=s;for(auto& x:c)x=static_cast<char>(std::tolower(static_cast<unsigned char>(x)));return c.find("cmake.exe")!=std::string::npos||c.find("cmake -")!=std::string::npos||c.find("cmake\" -")!=std::string::npos;}
inline ExternalProcessResult runCommand(const std::string&cmd){if(cmd.rfind("@jls-native ",0)!=0)return ExternalProcess::executarShell(cmd,0);ExternalProcessResult r;r.iniciado=true;try{std::istringstream in(cmd);std::string tag,op,x;in>>tag>>op;Strings args;while(in>>x)args.push_back(decode(x));require(args.size()>=2,"Utilitario nativo: argumentos ausentes");
if (op == "exec" || op == "publish") {
    const auto output = normal(fs::current_path(), args[0]);
    const Strings argv(args.begin() + 2, args.end());
    if (op == "exec")
        return ExternalProcess::executar(args[1], argv, 0);
    const auto temporary = output.parent_path() / (output.filename().u8string() + ".jls-link.exe");
    fs::remove(temporary);
    struct Cleanup { fs::path path; ~Cleanup(){std::error_code ec; fs::remove(path, ec);} } cleanup{temporary};
    r = ExternalProcess::executar(args[1], argv, 0);
    if (!r.iniciado || r.exitCode != 0)
        return r;
    require(fs::is_regular_file(temporary) && fs::file_size(temporary) > 0, "Linker nao gerou o executavel");
#ifdef _WIN32
    require(MoveFileExW(temporary.c_str(), output.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH),
            "Falha publicando executavel: " + output.u8string() + " (Windows " + std::to_string(GetLastError()) + ")");
#else
    fs::rename(temporary, output);
#endif
    return r;
}
if(op=="archive"){
    require(args.size()>=5,"archive: argumentos insuficientes");
    const auto output=normal(fs::current_path(),args[0]);
    require(output.extension()==".a"||output.extension()==".lib","archive: extensao invalida");
    require(args[3]=="qc"||args[3]=="cr"||args[3]=="rc"||args[3]=="rcs"||args[3]=="crs"||args[3]=="qcs","archive: flags nao suportadas");
    auto temp=output;temp+=".jls-archive-tmp";
    require(!fs::exists(temp),"Arquivo temporario anterior: "+temp.u8string());
    struct Cleanup{fs::path p;~Cleanup(){std::error_code ec;fs::remove(p,ec);}} cleanup{temp};
    Strings argv{args[3],temp.u8string()};argv.insert(argv.end(),args.begin()+4,args.end());
    r=ExternalProcess::executar(args[2],argv,0);if(!r.iniciado||r.exitCode!=0)return r;
    if(!args[1].empty()){
        auto ran=ExternalProcess::executar(args[1],{temp.u8string()},0);
        r.stdoutText+=ran.stdoutText;r.stderrText+=ran.stderrText;r.erro+=ran.erro;r.outputTruncated=r.outputTruncated||ran.outputTruncated;
        if(!ran.iniciado||ran.exitCode!=0){r.iniciado=ran.iniciado;r.exitCode=ran.exitCode;return r;}
    }
    require(fs::is_regular_file(temp)&&fs::file_size(temp)>0,"archive: saida ausente ou vazia");
#ifdef _WIN32
    require(MoveFileExW(temp.c_str(),output.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0,"archive: falha na troca (Windows "+std::to_string(GetLastError())+")");
#else
    fs::rename(temp,output);
#endif
    return r;
}auto base=normal(fs::current_path(),args[0]);if(op=="make_directory"){for(size_t i=1;i<args.size();++i)fs::create_directories(normal(base,args[i]));}else if(op=="copy"||op=="copy_if_different"){require(args.size()==3,"copy: esperado origem/destino");auto a=normal(base,args[1]),b=normal(base,args[2]);require(fs::is_regular_file(a),"Origem ausente: "+a.u8string());if(fs::is_directory(b))b/=a.filename();if(op=="copy"||!fs::is_regular_file(b)||fs::file_size(a)!=fs::file_size(b)||read(a)!=read(b))fs::copy_file(a,b,fs::copy_options::overwrite_existing);}else throw std::runtime_error("Utilitario nativo desconhecido: "+op);r.exitCode=0;}catch(const std::exception&e){r.exitCode=1;r.erro=e.what();}return r;}
inline bool terminalAttached(){
#ifdef _WIN32
 DWORD mode=0;return GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE),&mode)!=0;
#else
 return isatty(STDOUT_FILENO)!=0;
#endif
}
inline bool tty(){
#ifdef _WIN32
 DWORD mode=0;auto h=GetStdHandle(STD_OUTPUT_HANDLE);return GetConsoleMode(h,&mode)&&SetConsoleMode(h,mode|ENABLE_VIRTUAL_TERMINAL_PROCESSING);
#else
 return terminalAttached();
#endif
}
inline size_t terminalWidth(){
#ifdef _WIN32
 CONSOLE_SCREEN_BUFFER_INFO info{};if(GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE),&info))return static_cast<size_t>(info.srWindow.Right-info.srWindow.Left+1);
#else
 winsize w{};if(ioctl(STDOUT_FILENO,TIOCGWINSZ,&w)==0&&w.ws_col)return w.ws_col;
#endif
 return 80;
}
inline void atomicState(const fs::path& p,const std::string& data){auto tmp=p;tmp+=".tmp";write(tmp,data);
#ifdef _WIN32
 require(MoveFileExW(tmp.c_str(),p.c_str(),MOVEFILE_REPLACE_EXISTING)!=0,"Falha atualizando cache: "+p.u8string());
#else
 fs::rename(tmp,p);
#endif
}
inline Strings responsePaths(const Task&t){Strings out;if(t.rule.find("LINKER")==std::string::npos)return out;static const std::regex re(R"rsp(@"([^"]+)"|"@([^"]+)"|@([^\s"&]+))rsp");for(std::sregex_iterator i(t.command.begin(),t.command.end(),re),e;i!=e;++i){for(int n=1;n<=3;++n)if((*i)[n].matched){auto x=(*i)[n].str();if(fs::u8path(x).extension()==".rsp")out.push_back(x);}}return out;}
inline void applyProfile(Plan&p,const std::string& profile){if(profile=="release")return;for(auto&t:p.tasks){if(t.rule.find("CXX_COMPILER")==std::string::npos&&t.rule.find("C_COMPILER")==std::string::npos)continue;auto& c=t.command;require(c.find(" -c ")!=std::string::npos&&c.find_first_of("&|<>;\r\n")==std::string::npos&&c.find(" @")==std::string::npos,"Perfil nao suportado pela receita: "+t.out.front());c+=profile=="debug"?" -O0 -g -UNDEBUG":" -Og -g -UNDEBUG";t.reuse=false;}}
inline void structuredErrors(const std::string& raw){static const std::regex gcc(R"(^(.+):([0-9]+):([0-9]+): (fatal error|error|warning|note): (.*)$)");static const std::regex gccLine(R"(^(.+):([0-9]+): (fatal error|error|warning|note): (.*)$)");std::istringstream in(raw);std::string line;size_t shown=0;while(std::getline(in,line)&&shown<12){std::smatch m;bool col=std::regex_match(line,m,gcc);if(!col&&!std::regex_match(line,m,gccLine))continue;const auto level=m[col?4:3].str();if(level=="note")continue;std::cerr<<"[DIAG] "<<level<<" | "<<m[1].str()<<":"<<m[2].str();if(col)std::cerr<<":"<<m[3].str();auto msg=m[col?5:4].str();std::cerr<<" | "<<msg<<'\n';if(msg.find("No such file or directory")!=std::string::npos)std::cerr<<"  Dica: confira o include e o diretorio de cabecalhos.\n";else if(msg.find("was not declared")!=std::string::npos)std::cerr<<"  Dica: confira declaracao, namespace e includes.\n";else if(msg.find("expected")!=std::string::npos)std::cerr<<"  Dica: revise a sintaxe na linha indicada e na anterior.\n";++shown;}}
inline std::string pythonExe(){auto p=ExternalProcess::localizar({"python.exe","python3.exe","python3","python"});require(!p.empty(),"Python nao localizado no PATH");return p;}
inline unsigned automaticJobs()
{
    unsigned jobs = std::clamp(std::thread::hardware_concurrency(), 1u, 8u);
#ifdef _WIN32
    MEMORYSTATUSEX memory{};
    memory.dwLength = sizeof(memory);
    if (GlobalMemoryStatusEx(&memory)) {
        constexpr auto bytesPerJob = 1536ull * 1024 * 1024;
        const auto byMemory = std::clamp(memory.ullAvailPhys / bytesPerJob, 1ull, 8ull);
        jobs = std::min(jobs, static_cast<unsigned>(byMemory));
    }
#endif
    return jobs;
}
using GraphFactory = std::function<Plan(const std::string&, const std::string&)>;
using ProgressObserver = std::function<void(std::size_t completed, std::size_t total,
                                            const std::string& operation, const std::string& task)>;
inline int execute(const Strings& args,bool allowColor=true,const GraphFactory& graph={},const ProgressObserver& observer={}){try{const bool interactive=terminalAttached();const bool color=allowColor&&tty();auto paint=[&](const std::string& s,const char* ansi){return color?std::string("\x1b[")+ansi+"m"+s+"\x1b[0m":s;};bool clean=false,status=false,strict=false,verbose=false,fastCache=false,verifyCache=false;std::string target,profile="release";unsigned jobs=2;for(size_t i=2;i<args.size();++i){auto a=args[i];if(a=="--help"||a=="-h"){std::cout<<"jls run build [--parallel auto|1..8] [--clean] [--status] [--strict] [--verbose] [--target NAME|--all] [--profile release|debug|development] [--fast-cache|--verify-cache]\n";return 0;}if(a=="--clean")clean=true;else if(a=="--status")status=true;else if(a=="--strict")strict=true;else if(a=="--verbose")verbose=true;else if(a=="--fast-cache")fastCache=true;else if(a=="--verify-cache")verifyCache=true;else if(a=="--release"||a=="--debug"||a=="--development")profile=a.substr(2);else if(a=="--profile"&&i+1<args.size())profile=args[++i];else if(a=="--all")target="all";else if(a=="--target"&&i+1<args.size())target=args[++i];else if(a=="--parallel"&&i+1<args.size()){auto n=args[++i];if(n=="auto"){jobs=automaticJobs();continue;}require(!n.empty()&&n.find_first_not_of("0123456789")==std::string::npos&&n.size()<=2,"Paralelismo invalido");jobs=static_cast<unsigned>(std::stoul(n));require(jobs>=1&&jobs<=8,"Use 1..8 processos");}else throw std::runtime_error("Opcao desconhecida: "+a);}const auto started=std::chrono::steady_clock::now();
 require(profile=="release"||profile=="debug"||profile=="development","Perfil invalido");require(!(fastCache&&verifyCache),"Escolha --fast-cache ou --verify-cache");auto p=graph?graph(target.empty()?"jls":target,profile):load(locate());require(target.empty()||p.target==target,"Plano importado para "+p.target+". Reimporte com --target "+target);require(fs::is_directory(p.build),"Diretorio de build ausente");auto state=p.build/".jls-native";fs::create_directories(state);Lock lock(state/"lock",static_cast<bool>(graph));ToolchainSearchPath toolchainPath(p.toolchainBin);if(p.prepare){p.prepare(p);require(!p.tasks.empty(),"Grafo nativo vazio");}std::cout<<paint("=== JLScript Native Build ===","1;35")<<"\nTarget: "<<p.target<<" | Perfil: "<<profile<<" | Processos: "<<jobs<<" | Tarefas: "<<p.tasks.size()<<"\n[PREP] Verificando inventario e configuracao...\n"<<std::flush;Strings inventory;std::vector<fs::path> headers;collect(p.root,p.root/"src",inventory,headers);collect(p.root,p.root/"include",inventory,headers);std::sort(inventory.begin(),inventory.end());std::sort(p.source.begin(),p.source.end());for(const auto& c:p.config){auto path=normal(p.root,c);require(fs::is_regular_file(path)&&fs::last_write_time(path)<=fs::last_write_time(p.file),"Configuracao alterada: reimporte o plano: "+c);}
 if(!graph&&inventory!=p.source){std::cout<<"[GRAPH] Arquivos adicionados/removidos; atualizando plano nativo...\n"<<std::flush;auto script=p.root/"tools"/"native_graph.py";require(fs::is_regular_file(script),"Atualizador de grafo ausente");auto r=ExternalProcess::executar(pythonExe(),{script.u8string(),"--plan",p.file.u8string(),"--locked"},0);std::cout<<r.stdoutText;std::cerr<<r.stderrText<<r.erro;require(r.iniciado&&r.exitCode==0,"Grafo nao atualizado; nenhuma compilacao iniciada.");p=load(p.file);std::sort(p.source.begin(),p.source.end());require(p.source==inventory,"Inventario mudou durante atualizacao; execute novamente");std::cout<<"[GRAPH] Tarefas: "<<p.tasks.size()<<'\n';}std::sort(headers.begin(),headers.end());if(!graph)applyProfile(p,profile);
 // Inputs are stable during a build. Invalidate produced outputs as tasks finish.
 struct Memo{std::string meta,digest;};std::unordered_map<std::string,Memo> memo,persisted;
 const auto digestFile=state/"digests-v06.txt";size_t hashReads=0,hashHits=0;
 if(fastCache){std::ifstream f(digestFile);std::string k,m,d;while(f>>std::quoted(k)>>m>>d)persisted[k]={m,d};}
 auto digest=[&](const fs::path& f,bool content){auto k=key(f);auto it=memo.find(k);if(it==memo.end()){it=memo.emplace(k,Memo{fingerprint(f,false),{}}).first;}auto& entry=it->second;if(!content||entry.meta=="missing")return entry.meta;if(!entry.digest.empty()){++hashHits;return entry.digest;}auto prev=persisted.find(k);if(fastCache&&prev!=persisted.end()&&prev->second.meta==entry.meta){entry.digest=prev->second.digest;++hashHits;}else{entry.digest=fingerprint(f,true);++hashReads;}persisted[k]=entry;return entry.digest;};
 std::cout<<"[PREP] Verificando "<<headers.size()<<" cabecalhos...\n"<<std::flush;Hash hh,hn;for(const auto& h:headers){hn.add(key(h));hh.add(key(h));hh.add(digest(h,true));}const auto headerHash=hh.str(),headerNames=hn.str();Scope cwd(p.build);std::map<std::string,size_t> producer;for(size_t i=0;i<p.tasks.size();++i)for(const auto& x:p.tasks[i].out){auto k=key(normal(p.build,x));auto entry=producer.emplace(k,i);require(entry.second||entry.first->second==i,"Saida duplicada: "+x);}auto depIndex=[&](const std::string& x){auto it=producer.find(key(normal(p.build,x)));return it==producer.end()?p.tasks.size():it->second;};size_t cmakes=0;for(const auto&t:p.tasks)if(cmakeCommand(t.command)){++cmakes;std::cout<<"[CMAKE] "<<t.out.front()<<'\n';}if(cmakes){std::cout<<"[AVISO] "<<cmakes<<" tarefa(s) importada(s) ainda usam utilitarios CMake.\n";require(!strict,"--strict: remova chamadas CMake do plano antes de compilar");}std::vector<bool> done(p.tasks.size()),changed(p.tasks.size());size_t completed=0,built=0,cached=0,failedCount=0;
 auto stamp=[&](const Task&t){Hash h;h.add(key(normal(p.build,t.out.front())));return state/(h.str()+".state");};
 auto signature=[&](const Task&t){Hash h;h.add(t.command);h.add(t.rule);for(const auto& rsp:responsePaths(t)){auto f=normal(p.build,rsp);require(fs::is_regular_file(f),"Response file ausente: "+rsp);h.add(digest(f,true));}if(compilerTask(t)){h.add(headerNames);if(t.dep.empty())h.add(headerHash);}for(const auto& x:t.in){auto j=depIndex(x);if(j<p.tasks.size()&&(p.tasks[j].rule=="phony"||virtualOutput(p.tasks[j],x)))continue;auto f=normal(p.build,x);h.add(key(f));h.add(digest(f,fs::is_regular_file(f)&&fs::file_size(f)<=8*1024*1024));}for(const auto& x:t.dep){auto f=normal(p.build,x);h.add(key(f));h.add(digest(f,headerFile(f)));}for(const auto& x:t.out){if(virtualOutput(t,x))continue;auto f=normal(p.build,x);h.add(key(f));h.add(fingerprint(f,false));}return h.str();};
 auto ready=[&](const Task&t){for(const auto* xs:{&t.in,&t.order})for(const auto& x:*xs){auto j=depIndex(x);if(j<p.tasks.size()&&!done[j])return false;}return true;};
 auto upstream=[&](const Task&t){for(const auto& x:t.in){auto j=depIndex(x);if(j<p.tasks.size()&&changed[j])return true;}return false;};
 auto outputs=[&](const Task&t){for(const auto& x:t.out)if(!virtualOutput(t,x)&&!fs::exists(normal(p.build,x)))return false;return true;};
 auto canReuse=[&](const Task&t){if(verifyCache||!t.reuse||fs::exists(stamp(t))||fs::exists(stamp(t).string()+".attempted")||!outputs(t)||!t.virtualOut.empty())return false;auto oldest=fs::last_write_time(normal(p.build,t.out.front()));for(const auto&x:t.out)oldest=std::min(oldest,fs::last_write_time(normal(p.build,x)));for(const auto* xs:{&t.in,&t.dep})for(const auto&x:*xs){auto j=depIndex(x);if(j<p.tasks.size()&&(p.tasks[j].rule=="phony"||virtualOutput(p.tasks[j],x)))continue;auto f=normal(p.build,x);if(!fs::exists(f)||fs::last_write_time(f)>oldest)return false;}if(compilerTask(t)&&t.dep.empty())for(const auto& h:headers)if(fs::last_write_time(h)>oldest)return false;return fs::last_write_time(p.file)>=oldest;};
 bool liveLine=false;size_t lastWidth=0;auto clearLive=[&](){if(liveLine){std::cout<<'\r'<<std::string(lastWidth,' ')<<'\r'<<std::flush;liveLine=false;}};
 auto live=[&](std::string line){if(!interactive){std::cout<<line<<'\n'<<std::flush;return;}clearLive();auto width=terminalWidth();if(width>2&&line.size()>=width)line.resize(width-1);lastWidth=line.size();std::cout<<paint(line,"35")<<std::flush;liveLine=true;};
 auto elapsed=[&](){return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-started).count();};
 auto taskName=[&](const Task&t){if(compilerTask(t))for(const auto&x:t.in)if(sourceFile(fs::u8path(x)))return fs::u8path(x).filename().u8string();return fs::u8path(t.out.front()).filename().u8string();};
 auto progress=[&](const std::string& tag,const Task&t){if(observer)observer(completed,p.tasks.size(),tag,taskName(t));auto percent=100*completed/p.tasks.size();std::ostringstream line;line<<'['<<std::string(percent/5,'#')<<std::string(20-percent/5,'-')<<"] "<<std::setw(3)<<percent<<"% "<<tag<<" "<<taskName(t)<<" ("<<completed<<'/'<<p.tasks.size()<<") | "<<elapsed()/1000<<"s";if(interactive&&!verbose&&!status)live(line.str());else{clearLive();std::cout<<paint(line.str(),tag=="OK"||tag=="CACHE"?"32":"36")<<'\n'<<std::flush;}};
 auto lastScan=std::chrono::steady_clock::now();
 auto scanProgress=[&](){auto now=std::chrono::steady_clock::now();if(now-lastScan>=std::chrono::seconds(interactive?1:5)){std::ostringstream line;line<<"[CHECK] "<<completed<<'/'<<p.tasks.size()<<" | "<<100*completed/p.tasks.size()<<"% | cache: "<<cached<<" | "<<elapsed()/1000<<"s";live(line.str());lastScan=now;}};
 while(completed<p.tasks.size()){bool advanced=false;std::vector<size_t> batch;for(size_t i=0;i<p.tasks.size()&&batch.size()<jobs;++i){scanProgress();if(done[i]||!ready(p.tasks[i]))continue;auto&t=p.tasks[i];bool dirty=upstream(t);if(t.rule=="phony"){changed[i]=dirty;done[i]=true;++completed;advanced=true;continue;}for(const auto* xs:{&t.in,&t.order})for(const auto& x:*xs){auto j=depIndex(x);if(j==p.tasks.size())require(fs::exists(normal(p.build,x)),"Entrada ausente: "+x);}if(!t.depfile.empty()){auto freshDeps=depfilePaths(normal(p.build,t.depfile));if(!freshDeps.empty())t.dep=std::move(freshDeps);else if(fs::exists(stamp(t).string()+".compiled"))t.dep.clear();}else if(compilerTask(t)&&fs::exists(stamp(t).string()+".compiled"))t.dep.clear();auto sig=signature(t);bool fresh=t.virtualOut.size()!=t.out.size()&&!clean&&!dirty&&outputs(t)&&(read(stamp(t))==sig||canReuse(t));if(fresh){if(!status)write(stamp(t),sig);done[i]=true;++completed;++cached;advanced=true;if(verbose||observer)progress("CACHE",t);continue;}if(status){done[i]=changed[i]=true;++completed;++built;advanced=true;progress("PENDENTE",t);continue;}batch.push_back(i);}
 if(batch.empty()){require(advanced,"Grafo bloqueado/ciclico");continue;}std::vector<std::future<ExternalProcessResult>> running;std::map<size_t,std::vector<std::pair<fs::path,fs::path>>> backups;for(auto i:batch){auto&t=p.tasks[i];for(const auto& x:t.out){auto f=normal(p.build,x);if(!f.parent_path().empty())fs::create_directories(f.parent_path());if(t.command.rfind("@jls-native publish ",0)!=0&&f.extension()==".exe"&&fs::is_regular_file(f)){
#ifdef _WIN32
 wchar_t exe[32768];auto len=GetModuleFileNameW(nullptr,exe,32768);if(len&&len<32768)require(key(fs::path(std::wstring(exe,len)))!=key(f),"Execute o JLS a partir de bin/ ou de uma copia externa a build/: o exe de destino esta em uso.");
#endif
 auto backup=stamp(t);backup+=std::to_string(backups[i].size())+".previous";fs::copy_file(f,backup,fs::copy_options::overwrite_existing);backups[i].push_back({f,backup});}}std::error_code ec;fs::remove(stamp(t),ec);write(stamp(t).string()+".attempted","1");progress("BUILD",t);if(verbose)std::cout<<t.command<<'\n'<<std::flush;running.push_back(std::async(std::launch::async,[cmd=t.command](){return runCommand(cmd);}));}bool failed=false;std::vector<bool> received(batch.size(),false);size_t pending=batch.size();auto lastTick=std::chrono::steady_clock::now();size_t frame=0;
 while(pending){bool got=false;for(size_t k=0;k<batch.size();++k){if(received[k]||running[k].wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)continue;clearLive();received[k]=true;--pending;got=true;auto i=batch[k];auto&t=p.tasks[i];auto r=running[k].get();auto log=stamp(t);log.replace_extension(".log");write(log,r.stdoutText+r.stderrText+r.erro+(r.outputTruncated?"\n[saida truncada]\n":""));if(r.exitCode!=0||!r.iniciado||!outputs(t)){failed=true;++failedCount;for(const auto& b:backups[i]){std::error_code ec;fs::copy_file(b.second,b.first,fs::copy_options::overwrite_existing,ec);if(ec)std::cerr<<"Backup preservado em "<<b.second.u8string()<<": "<<ec.message()<<'\n';}std::cerr<<"\n[ERRO] "<<taskName(t)<<" | codigo: "<<r.exitCode<<"\nRegra: "<<t.rule<<"\nSaida: "<<t.out.front()<<"\n";for(const auto& x:t.in)if(sourceFile(fs::u8path(x)))std::cerr<<"Fonte: "<<x<<'\n';if(!r.iniciado)std::cerr<<"Processo nao iniciou.\n";if(r.exitCode==0&&!outputs(t))std::cerr<<"Processo terminou sem criar a saida esperada.\n";structuredErrors(r.stdoutText+r.stderrText+r.erro);std::cerr<<r.stdoutText<<r.stderrText<<r.erro;if(r.outputTruncated)std::cerr<<"\n[AVISO] Captura truncada.\n";std::cerr<<"\nLog: "<<log.u8string()<<"\nComando: "<<t.command<<"\n";auto errorText=r.stdoutText+r.stderrText+r.erro;auto lower=errorText;for(auto& c:lower)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));if(lower.find("linha de comando muito longa")!=std::string::npos||lower.find("command line is too long")!=std::string::npos)std::cerr<<"Dica: execute python tools/upgrade_native_plan.py para corrigir o linker longo.\n";if(lower.find("permission denied")!=std::string::npos||lower.find("access is denied")!=std::string::npos||lower.find("acesso negado")!=std::string::npos)std::cerr<<"Dica: verifique se o executavel de destino esta aberto ou bloqueado.\n";if(lower.find("undefined reference")!=std::string::npos)std::cerr<<"Dica: confira objetos e bibliotecas do plano de link.\n";std::cerr<<std::flush;continue;}if(!r.stderrText.empty())std::cout<<r.stderrText;done[i]=changed[i]=true;++completed;++built;if(!t.depfile.empty()){t.dep=depfilePaths(normal(p.build,t.depfile));}else if(compilerTask(t)){t.dep.clear();}for(const auto& x:t.out){auto k=key(normal(p.build,x));memo.erase(k);persisted.erase(k);}write(stamp(t),signature(t));write(stamp(t).string()+".compiled","1");progress("OK",t);}
 if(pending&&std::chrono::steady_clock::now()-lastTick>=std::chrono::milliseconds(interactive?250:2000)){std::ostringstream line;line<<"["<<"|/-\\"[frame++%4]<<"] "<<100*completed/p.tasks.size()<<"% | "<<elapsed()/1000<<"s | Ativos: ";for(size_t k=0;k<batch.size();++k)if(!received[k])line<<taskName(p.tasks[batch[k]])<<"  ";live(line.str());lastTick=std::chrono::steady_clock::now();}if(pending&&!got)std::this_thread::sleep_for(std::chrono::milliseconds(80));}
 clearLive();if(failed){std::cerr<<"[FALHA] "<<failedCount<<" tarefa(s) falharam | "<<built<<" executadas | "<<cached<<" cache | "<<elapsed()/1000<<"s. Build interrompido.\n";return 1;}}
 clearLive();if(!status){std::ostringstream data;for(const auto& x:persisted)data<<std::quoted(x.first)<<' '<<x.second.meta<<' '<<x.second.digest<<'\n';atomicState(digestFile,data.str());}std::cout<<"[CACHE] "<<hashReads<<" hashes calculados | "<<hashHits<<" reutilizados"<<(fastCache?" | modo rapido (metadados)":" | verificacao de conteudo")<<'\n';auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-started).count();if(!status)std::cout<<paint("[####################] 100%","32")<<" | "<<completed<<'/'<<p.tasks.size()<<" tarefas verificadas\n";std::cout<<"\n"<<paint(status?"[STATUS]":"[OK]","1;32")<<" "<<built<<(status?" pendentes":" executadas")<<" | "<<cached<<" cache | "<<ms<<" ms\n";return 0;}catch(const std::exception&e){std::cerr<<"[BUILD] "<<e.what()<<'\n';return 1;}}
}
