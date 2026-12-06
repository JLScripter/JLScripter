#include "application/cli/system/system_metrics.hpp"
#include "application/cli/terminal/terminal_backend.hpp"
#include "application/cli/terminal/shell_task.hpp"
#include "application/cli/terminal/shell_state.hpp"
#include "application/cli/config_manager.hpp"
#include "application/cli/repl/prompt_renderer.hpp"
#include "application/cli/repl/line_buffer.hpp"
#include "application/cli/console.hpp"
#include "jls_version.hpp"
#include <cctype>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <vector>
#include <unordered_map>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2ipdef.h>
#include <windows.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <tlhelp32.h>
#include <psapi.h>
#endif

namespace jls::system {
namespace {
using Clock = std::chrono::steady_clock;
struct Field { std::string name, value; };
struct Section { std::string name; std::vector<Field> fields; };
std::string decimal(double value) { std::ostringstream out; out<<std::fixed<<std::setprecision(1)<<value; return out.str(); }
std::string quoted(const std::string& value) {
    std::ostringstream out; out<<'"';
    for(unsigned char c:value) { if(c=='"'||c=='\\')out<<'\\'<<c; else if(c<32)out<<"\\u"<<std::hex<<std::setw(4)<<std::setfill('0')<<unsigned(c); else out<<c; }
    out<<'"';return out.str();
}
#ifdef _WIN32
struct Handle { HANDLE value; ~Handle(){if(value && value!=INVALID_HANDLE_VALUE)CloseHandle(value);} };
std::string utf8(const wchar_t* value) {
    int size=WideCharToMultiByte(CP_UTF8,0,value,-1,nullptr,0,nullptr,nullptr);
    if(size<2)return {};
    std::string out(size,0);WideCharToMultiByte(CP_UTF8,0,value,-1,out.data(),size,nullptr,nullptr);out.pop_back();return out;
}
std::string registryText(HKEY root,const wchar_t* key,const wchar_t* name) {
    wchar_t value[512]{};DWORD bytes=sizeof(value);
    return RegGetValueW(root,key,name,RRF_RT_REG_SZ,nullptr,value,&bytes)==ERROR_SUCCESS?utf8(value):"indisponivel";
}
unsigned long long ticks(const FILETIME& value) { ULARGE_INTEGER n{};n.LowPart=value.dwLowDateTime;n.HighPart=value.dwHighDateTime;return n.QuadPart; }
struct CpuSample { unsigned long long idle=0,kernel=0,user=0; };
struct NetworkCounter { unsigned long long received=0,sent=0; };
using NetworkCounters=std::unordered_map<unsigned long long,NetworkCounter>;
NetworkCounters networkCounters() {
    MIB_IF_TABLE2* table=nullptr;
    if(GetIfTable2(&table)!=NO_ERROR)throw std::runtime_error("Contadores de rede indisponiveis.");
    struct FreeTable { MIB_IF_TABLE2* table;~FreeTable(){FreeMibTable(table);} } free{table};
    NetworkCounters counters;
    for(ULONG i=0;i<table->NumEntries;++i) {
        const auto& row=table->Table[i];
        if(row.OperStatus==IfOperStatusUp && row.Type!=IF_TYPE_SOFTWARE_LOOPBACK)
            counters.emplace(row.InterfaceLuid.Value,NetworkCounter{row.InOctets,row.OutOctets});
    }
    return counters;
}
class NetworkSampler {
    NetworkCounters previous;
    Clock::time_point sampled{};
public:
    Section sample() {
        if(sampled==Clock::time_point{}){previous=networkCounters();sampled=Clock::now();std::this_thread::sleep_for(std::chrono::milliseconds(120));}
        const auto current=networkCounters();const auto now=Clock::now();
        const double elapsed=std::chrono::duration<double>(now-sampled).count();
        unsigned long long received=0,sent=0;
        for(const auto& entry:current) {
            const auto before=previous.find(entry.first);
            if(before!=previous.end()) {
                if(entry.second.received>=before->second.received)received+=entry.second.received-before->second.received;
                if(entry.second.sent>=before->second.sent)sent+=entry.second.sent-before->second.sent;
            }
        }
        previous=current;sampled=now;
        return {"Rede (trafego agregado das interfaces)",{{"Recebendo (KiB/s)",decimal(received/1024.0/std::max(.001,elapsed))},{"Enviando (KiB/s)",decimal(sent/1024.0/std::max(.001,elapsed))},{"Interfaces ativas",std::to_string(current.size())}}};
    }
};
CpuSample cpuSample(){FILETIME i{},k{},u{};if(!GetSystemTimes(&i,&k,&u))throw std::runtime_error("GetSystemTimes falhou.");return {ticks(i),ticks(k),ticks(u)};}
struct Process { DWORD pid;std::string name;unsigned long long bytes=0,time=0;double cpu=-1; };
std::vector<Process> processes() {
    Handle snapshot{CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0)};
    if(snapshot.value==INVALID_HANDLE_VALUE)throw std::runtime_error("Lista de processos indisponivel.");
    PROCESSENTRY32W entry{};entry.dwSize=sizeof(entry);std::vector<Process> out;
    if(Process32FirstW(snapshot.value,&entry))do {
        Process p{entry.th32ProcessID,utf8(entry.szExeFile)};
        Handle process{OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|PROCESS_VM_READ,FALSE,p.pid)};
        if(process.value){PROCESS_MEMORY_COUNTERS memory{};if(GetProcessMemoryInfo(process.value,&memory,sizeof(memory)))p.bytes=memory.WorkingSetSize;FILETIME c{},e{},k{},u{};if(GetProcessTimes(process.value,&c,&e,&k,&u))p.time=ticks(k)+ticks(u);}
        out.push_back(p);
    }while(Process32NextW(snapshot.value,&entry));return out;
}
std::vector<Section> collect(const std::string& command,const std::string& filter,const std::string& sort,bool full,NetworkSampler* network=nullptr) {
    std::vector<Section> out;
    if(command=="info") {
        wchar_t host[256]{},user[256]{};DWORD hs=256,us=256;GetComputerNameW(host,&hs);GetUserNameW(user,&us);
        const auto key=L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
        out.push_back({"Sistema",{{"SO",registryText(HKEY_LOCAL_MACHINE,key,L"ProductName")},{"Versao",registryText(HKEY_LOCAL_MACHINE,key,L"DisplayVersion")},{"Build",registryText(HKEY_LOCAL_MACHINE,key,L"CurrentBuildNumber")},{"Arquitetura",JLS_ARCH},{"Hostname",utf8(host)},{"Usuario",utf8(user)}}});
    }
    if(command=="cpu"||command=="info"||command=="monitor") {
        const auto first=cpuSample();std::this_thread::sleep_for(std::chrono::milliseconds(120));const auto second=cpuSample();
        const auto total=second.kernel+second.user-first.kernel-first.user;
        const double usage=total?100.0*(total-(second.idle-first.idle))/total:0;
        SYSTEM_INFO info{};GetNativeSystemInfo(&info);DWORD bytes=0;GetLogicalProcessorInformationEx(RelationProcessorCore,nullptr,&bytes);
        std::vector<unsigned char> buffer(bytes);unsigned cores=0;
        if(bytes && GetLogicalProcessorInformationEx(RelationProcessorCore,reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buffer.data()),&bytes))
            for(DWORD at=0;at<bytes;){auto* p=reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buffer.data()+at);if(!p->Size)break;++cores;at+=p->Size;}
        DWORD mhz=0,len=sizeof(mhz);RegGetValueW(HKEY_LOCAL_MACHINE,L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",L"~MHz",RRF_RT_REG_DWORD,nullptr,&mhz,&len);
        out.push_back({"CPU",{{"Modelo",registryText(HKEY_LOCAL_MACHINE,L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",L"ProcessorNameString")},{"Arquitetura",JLS_ARCH},{"Nucleos",std::to_string(cores)},{"Threads",std::to_string(info.dwNumberOfProcessors)},{"Uso (%)",decimal(std::clamp(usage,0.0,100.0))},{"Clock nominal (MHz)",mhz?std::to_string(mhz):"indisponivel"}}});
    }
    if(command=="memory"||command=="info"||command=="monitor") {
        MEMORYSTATUSEX m{};m.dwLength=sizeof(m);if(!GlobalMemoryStatusEx(&m))throw std::runtime_error("Memoria indisponivel.");
        const double gib=1024.0*1024*1024;
        out.push_back({"RAM",{{"Total (GiB)",decimal(m.ullTotalPhys/gib)},{"Usada (GiB)",decimal((m.ullTotalPhys-m.ullAvailPhys)/gib)},{"Disponivel (GiB)",decimal(m.ullAvailPhys/gib)},{"Uso (%)",std::to_string(m.dwMemoryLoad)}}});
    }
    if(command=="disk"||command=="info"||(command=="monitor"&&full)) {
        wchar_t drives[512]{};const auto count=GetLogicalDriveStringsW(512,drives);if(!count||count>=512)throw std::runtime_error("Discos indisponiveis.");
        for(auto* drive=drives;*drive;drive+=wcslen(drive)+1) {
            const auto name=utf8(drive);if(!filter.empty()&&name.find(filter)==std::string::npos)continue;
            const auto type=GetDriveTypeW(drive);if(type!=DRIVE_FIXED&&type!=DRIVE_REMOVABLE)continue;
            ULARGE_INTEGER available{},total{},free{};if(!GetDiskFreeSpaceExW(drive,&available,&total,&free))continue;const double gib=1024.0*1024*1024;
            out.push_back({"Disco: "+name,{{"Total (GiB)",decimal(total.QuadPart/gib)},{"Usado (GiB)",decimal((total.QuadPart-free.QuadPart)/gib)},{"Livre (GiB)",decimal(available.QuadPart/gib)},{"Uso (%)",decimal(total.QuadPart?100.0*(total.QuadPart-free.QuadPart)/total.QuadPart:0)}}});
        }
    }
    if(command=="processes") {
        auto before=processes();const auto start=Clock::now();std::this_thread::sleep_for(std::chrono::milliseconds(120));auto entries=processes();
        const double elapsed=std::chrono::duration<double>(Clock::now()-start).count();const auto cpus=std::max(1u,std::thread::hardware_concurrency());
        for(auto& p:entries)for(const auto& b:before)if(p.pid==b.pid&&p.time>=b.time&&p.time&&b.time){p.cpu=std::clamp((p.time-b.time)/1e7/elapsed/cpus*100,0.0,100.0);break;}
        const auto lower=[](std::string s){std::transform(s.begin(),s.end(),s.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});return s;};
        entries.erase(std::remove_if(entries.begin(),entries.end(),[&](const auto& p){return !filter.empty()&&lower(p.name).find(lower(filter))==std::string::npos;}),entries.end());
        std::stable_sort(entries.begin(),entries.end(),[&](const auto& a,const auto& b){return sort=="cpu"?a.cpu>b.cpu:a.bytes>b.bytes;});
        Section section{"Processos (CPU amostrada; n/d = acesso indisponivel)",{}};
        for(size_t i=0;i<std::min(entries.size(),full?size_t(256):size_t(20));++i){const auto& p=entries[i];section.fields.push_back({std::to_string(p.pid)+" "+p.name,(p.cpu<0?"n/d":decimal(p.cpu)+"%")+" | "+(p.bytes?decimal(p.bytes/1048576.0)+" MiB":"RAM n/d")});}
        out.push_back(std::move(section));
    }
    if((command=="traffic"||command=="monitor")&&network)out.push_back(network->sample());
    if(command=="uptime"||command=="monitor"||command=="info") {
        const auto seconds=GetTickCount64()/1000;
        out.push_back({"Tempo de atividade",{{"Windows",std::to_string(seconds/86400)+"d "+std::to_string(seconds/3600%24)+"h "+std::to_string(seconds/60%60)+"m"}}});
    }
    if(command=="info") {repl::PromptRenderer renderer;const auto context=renderer.context();out.push_back({"Projeto",{{"Diretorio",context.cwd.u8string()},{"Projeto",context.project},{"Git",context.branch.empty()?"indisponivel":context.branch}}});if(full){auto p=collect("processes",filter,sort,false);out.insert(out.end(),p.begin(),p.end());}}
    return out;
}
#endif
std::string render(const std::vector<Section>& sections,bool json,int width) {
    std::ostringstream out;if(json)out<<'{';bool firstSection=true;
    for(const auto& section:sections){if(json){if(!firstSection)out<<',';out<<quoted(section.name)<<":{";}else out<<ThemeManager::aplicar(ColorToken::Title,section.name)<<":\n";
        bool first=true;for(const auto& field:section.fields){if(json){if(!first)out<<',';out<<quoted(field.name)<<':';
            const bool numeric=field.name=="Threads"||field.name=="Nucleos"||field.name=="Uso (%)"||field.name=="Interfaces ativas"||field.name.find("(GiB)")!=std::string::npos||field.name.find("(MHz)")!=std::string::npos||field.name.find("(KiB/s)")!=std::string::npos;
            if(numeric&&field.value!="indisponivel")out<<field.value;else out<<quoted(field.value);
        }else{auto line="  "+field.name+": "+repl::safeMetadata(field.value);
            while(repl::unicode::width(line)>std::max(20,width-1))line.resize(repl::unicode::previous(line,line.size()));
            if(field.name=="Uso (%)") {
                const double usage=std::stod(field.value);
                const int filled=std::clamp(static_cast<int>(usage/5),0,20);
                const auto bar="  ["+std::string(filled,'#')+std::string(20-filled,'-')+"] "+field.value+"%";
                out<<ThemeManager::aplicar(usage>=90?ColorToken::Error:usage>=70?ColorToken::Warning:ColorToken::Success,bar)<<'\n';
            } else out<<ThemeManager::aplicar(ColorToken::Secondary,line)<<'\n';}first=false;}
        if(json)out<<'}';else out<<'\n';firstSection=false;}
    if(json)out<<"}\n";
    return out.str();
}
}
int reportMetrics(const std::vector<std::string>& arguments,terminal::TerminalBackend* input) {
    const std::string command=arguments.empty()?"info":arguments[0];bool json=false,full=false,watch=false,once=false;std::string filter,sort="memory";int interval=500;
    for(size_t i=1;i<arguments.size();++i){
        const auto& arg=arguments[i];
        if(arg=="--json")json=true;
        else if(arg=="--full")full=true;
        else if(arg=="--watch")watch=true;
        else if(arg=="--once")once=true;
        else if(arg=="--interval"&&i+1<arguments.size()) {
            const auto value=arguments[++i];
            if(value.empty()||value.size()>5||!std::all_of(value.begin(),value.end(),[](unsigned char c){return std::isdigit(c);}))throw std::invalid_argument("--interval exige 100..10000 ms.");
            interval=std::stoi(value);if(interval<100||interval>10000)throw std::invalid_argument("--interval exige 100..10000 ms.");
        }
        else if((arg=="--filter"||arg=="--sort")&&i+1<arguments.size())(arg=="--filter"?filter:sort)=arguments[++i];
        else throw std::invalid_argument("Opcao invalida: "+arg);
    }
    if(command=="monitor"&&!once&&!json&&input&&input->capabilities().interactive)watch=true;
    if(once&&watch)throw std::invalid_argument("Escolha --once ou --watch.");
    if(sort!="memory"&&sort!="cpu")throw std::invalid_argument("--sort exige memory ou cpu.");
    if(watch && (json||!input||!input->capabilities().interactive))throw std::invalid_argument("--watch exige terminal interativo e saida textual; use --json para coleta unica.");
#ifdef _WIN32
    const bool ansi=input&&input->capabilities().ansi;
    terminal::ShellActivity activity(watch?terminal::ShellState::Watch:terminal::ShellState::Busy);
    if(watch)input->activateInput();
    struct Restore {terminal::TerminalBackend* input;bool watch,ansi;~Restore(){if(watch){if(ansi)std::cout<<"\033[?1049l";input->activateExecution();}}} restore{input,watch,ansi};
    if(watch&&ansi)std::cout<<"\033[?1049h";
    auto next=Clock::now();const auto started=next;auto previousFrame=next;bool cancelled=false;unsigned long long frames=0;
    NetworkSampler network;
    do {
        if(Clock::now()>=next){
            std::string report;
            const auto frameStart=Clock::now();
            {
                const auto config=ConfigManager::carregar().terminal;
                terminal::ShellTask task((!watch||frames==0)&&!json&&input&&input->capabilities().interactive&&config.effectsEnabled&&config.spinner&&config.effectsSpeed!="off","Coletando dados reais...",config.effectsSpeed=="fast"?60:config.effectsSpeed=="relaxed"?160:100,ansi);
                auto sections=collect(command,filter,sort,full,&network);
                if(command=="monitor"&&!json)for(auto& section:sections) {
                    if(section.name=="CPU")section.fields.erase(std::remove_if(section.fields.begin(),section.fields.end(),[](const auto& field){return field.name!="Modelo"&&field.name!="Threads"&&field.name!="Uso (%)";}),section.fields.end());
                    if(section.name=="RAM")section.fields.erase(std::remove_if(section.fields.begin(),section.fields.end(),[](const auto& field){return field.name=="Disponivel (GiB)";}),section.fields.end());
                }
                if(command=="monitor")sections.insert(sections.begin(),{"JLShell Monitor",{{"Modo","ao vivo: CPU, RAM e trafego local"},{"Intervalo solicitado",std::to_string(interval)+" ms"}}});
                report=render(sections,json,input?input->columns():120);
            }
            const auto collected=Clock::now();const double collectionMs=std::chrono::duration<double,std::milli>(collected-frameStart).count();
            const double frameSeconds=std::chrono::duration<double>(collected-previousFrame).count();previousFrame=collected;++frames;
            if(watch){if(ansi)std::cout<<"\033[H\033[J";else TerminalConsole::limpar();}
            if(watch) {
                std::istringstream lines(report);std::string line;int remaining=std::max(1,input->rows()-5);
                while(remaining>0&&std::getline(lines,line)) {
                    if(command=="monitor"&&line.empty())continue;
                    std::cout<<line<<'\n';--remaining;
                }
                std::cout<<ThemeManager::aplicar(ColorToken::Status,"Monitoramento ativo | Ctrl+C para voltar ao JLShell")<<'\n'
                         <<ThemeManager::aplicar(ColorToken::Info,"Atualizacao "+std::to_string(frames)+" | Coleta "+decimal(collectionMs)+" ms | Atualizacoes/s "+(frames>1?decimal(1/std::max(.001,frameSeconds)):"medindo"))<<'\n'
                         <<"Sessao: "<<decimal(std::chrono::duration<double>(collected-started).count())<<" s | taxa do painel, nao FPS de jogos\n";
            } else std::cout<<report;
            std::cout<<std::flush;
            next=frameStart+std::chrono::milliseconds(interval);
        }
        if(watch){const auto event=input->read();cancelled=event.key==terminal::Key::Cancel||event.key==terminal::Key::Eof;}
    }while(watch&&!cancelled);
    return 0;
#else
    throw std::runtime_error("Metricas detalhadas disponiveis no Windows; use as consultas POSIX existentes.");
#endif
}
}
