#include "application/cli/system/system_companion.hpp"
#include "application/cli/system/system_metrics.hpp"
#include "application/cli/repl/prompt_renderer.hpp"
#include "application/cli/repl/line_renderer.hpp"
#include "application/cli/repl/line_buffer.hpp"
#include "platform/external_url.hpp"
#include "platform/external_process.hpp"
#include "jls_version.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>
#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#include <iphlpapi.h>
#include <ws2tcpip.h>
#include <tlhelp32.h>
#include <shellapi.h>
#else
#include <csignal>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace jls::system
{
    namespace
    {
        void require(const RequestContext &request, Capability capability)
        {
            const auto permission = PermissionBroker::authorize(request, capability);
            if (permission != Decision::Allow)
                throw std::runtime_error(permission == Decision::Confirm ? "Esta operacao exige confirmacao local explicita." : "Operacao bloqueada para esta origem.");
        }
        void listDirectory(const std::filesystem::path &path, bool tree)
        {
            namespace fs = std::filesystem;
            std::error_code error;
            if (!fs::is_directory(path, error))
                throw std::runtime_error("Diretorio nao encontrado.");
            if (tree)
            {
                auto it = fs::recursive_directory_iterator(path, fs::directory_options::skip_permission_denied, error);
                for (unsigned int count = 0; !error && it != fs::recursive_directory_iterator{} && count < 256; it.increment(error), ++count)
                {
                    if (it.depth() >= 2 || it->is_symlink(error))
                        it.disable_recursion_pending();
                    std::cout << std::string(static_cast<std::size_t>(it.depth()) * 2, ' ') << repl::safeMetadata(it->path().filename().u8string()) << '\n';
                }
            }
            else
            {
                auto it = fs::directory_iterator(path, fs::directory_options::skip_permission_denied, error);
                for (unsigned int count = 0; !error && it != fs::directory_iterator{} && count < 256; it.increment(error), ++count)
                    std::cout << (it->is_directory(error) ? "[dir] " : "      ") << repl::safeMetadata(it->path().filename().u8string()) << '\n';
            }
            if (error)
                throw std::runtime_error("Nao foi possivel listar parte do diretorio.");
        }
#ifdef _WIN32
        std::string utf8(const wchar_t *text)
        {
            const int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
            if (size <= 1)
                return {};
            std::string value(static_cast<std::size_t>(size), 0);
            WideCharToMultiByte(CP_UTF8, 0, text, -1, value.data(), size, nullptr, nullptr);
            value.pop_back();
            return value;
        }
#endif
    }
    int SystemCompanion::execute(const std::vector<std::string> &arguments, const RequestContext &request, terminal::TerminalBackend* input)
    {
        namespace fs = std::filesystem;
        const auto command = arguments.empty() ? "info" : arguments.front();
        const auto path = arguments.size() > 1 ? fs::u8path(arguments[1]) : fs::current_path();
        if (command == "ls" || command == "dir" || command == "tree")
        {
            require(request, Capability::ReadWorkspace);
            listDirectory(path, command == "tree");
            return 0;
        }
        if (command == "cat")
        {
            require(request, Capability::ReadWorkspace);
            if (arguments.size() != 2 || !fs::is_regular_file(path))
                throw std::invalid_argument("Uso: .system cat <arquivo de texto>");
            if (fs::file_size(path) > 256 * 1024)
                throw std::runtime_error("Arquivo maior que o limite de visualizacao (256 KiB).");
            std::ifstream input(path, std::ios::binary);
            std::string content((std::istreambuf_iterator<char>(input)), {});
            if (content.find('\0') != std::string::npos)
                throw std::runtime_error("Arquivo binario; use um visualizador adequado.");
            std::cout << repl::unicode::sanitize(repl::LineRenderer::plain(content), true) << '\n';
            return 0;
        }
        if (command == "open")
        {
            require(request, Capability::OpenExternal);
            if (arguments.size() != 2)
                throw std::invalid_argument("Uso: .system open <arquivo|diretorio|https://endereco>");
            if (arguments[1].rfind("https://", 0) == 0 || arguments[1].rfind("http://", 0) == 0)
                ExternalUrl::open(arguments[1]);
            else
            {
                if (!fs::exists(path))
                    throw std::runtime_error("Arquivo ou diretorio nao encontrado.");
#ifdef _WIN32
                if (reinterpret_cast<std::uintptr_t>(ShellExecuteW(nullptr, L"open", fs::absolute(path).c_str(), nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
                    throw std::runtime_error("O sistema nao conseguiu abrir este arquivo.");
#else
                const auto opener = ExternalProcess::localizar({"termux-open", "xdg-open", "open"});
                if (opener.empty() || ExternalProcess::executar(opener, {fs::absolute(path).u8string()}, 10000).exitCode != 0)
                    throw std::runtime_error("Visualizador do sistema indisponivel.");
#endif
            }
            return 0;
        }
        if (command == "which" || command == "where")
        {
            require(request, Capability::ReadWorkspace);
            if (arguments.size() != 2)
                throw std::invalid_argument("Uso: .system which <programa>");
            std::vector<std::string> names{arguments[1]};
#ifdef _WIN32
            if (path.extension().empty())
                for (const char *extension : {".exe", ".cmd", ".bat"})
                    names.push_back(arguments[1] + extension);
#endif
            const auto found = ExternalProcess::localizar(names);
            std::cout << (found.empty() ? "Programa nao encontrado no PATH." : repl::safeMetadata(found)) << '\n';
            return found.empty() ? 1 : 0;
        }
        require(request, Capability::SystemInfo);
        if (command == "help") {
            std::cout << ".system info [--full|--json]  Sistema, CPU, RAM, discos e projeto\n"
                         ".monitor [--interval 500] [--once|--json]  Painel de desempenho ao vivo\n"
                         ".traffic [--watch]  Trafego local em KiB/s, nao teste de banda da internet\n"
                         ".uptime  Tempo desde a inicializacao do Windows\n"
                         ".system cpu|memory [--watch|--json]  Metricas reais; Ctrl+C encerra watch\n"
                         ".system disk [--filter C:] [--json]  Discos locais\n"
                         ".system processes [--sort memory|cpu] [--filter nome] [--full|--json|--watch]\n"
                         ".system network  Interfaces e enderecos locais\n"
                         ".system ls|tree|cat|open|which <caminho>  Arquivos, navegador e programas\n";
            return 0;
        }
#ifdef _WIN32
        if(command=="info" || command=="cpu" || command=="memory" || command=="disk" || command=="processes" || command=="monitor" || command=="traffic" || command=="uptime")
            return reportMetrics(arguments,input);
#endif
        if (command == "info")
        {
            repl::PromptRenderer prompt;
            const auto context = prompt.context();
            std::cout << "JLScript " JLS_VERSION " | " JLS_ARCH "\n"
#ifdef _WIN32
                      << "Sistema: Windows\n"
#else
                      << "Sistema: POSIX\n"
#endif
                      << "Diretorio: " << repl::safeMetadata(context.cwd.u8string()) << '\n'
                      << "Projeto: " << context.project << '\n';
            execute({"cpu"}, request);
            execute({"memory"}, request);
            execute({"disk"}, request);
            return 0;
        }
        if (command == "cpu")
        {
            std::cout << "CPU: " << std::thread::hardware_concurrency() << " processadores logicos\n";
            return 0;
        }
        if (command == "disk")
        {
            const auto space = fs::space(path);
            std::cout << "Disco: " << space.available / (1024 * 1024) << " MiB disponiveis / " << space.capacity / (1024 * 1024) << " MiB\n";
            return 0;
        }
        if (command == "memory")
        {
#ifdef _WIN32
            MEMORYSTATUSEX memory{};
            memory.dwLength = sizeof(memory);
            if (!GlobalMemoryStatusEx(&memory))
                throw std::runtime_error("Memoria do sistema indisponivel.");
            std::cout << "RAM: " << memory.ullAvailPhys / (1024 * 1024) << " MiB disponiveis / " << memory.ullTotalPhys / (1024 * 1024) << " MiB\n";
#else
            std::ifstream input("/proc/meminfo");
            std::string line;
            for (int count = 0; count < 3 && std::getline(input, line); ++count)
                std::cout << repl::safeMetadata(line) << '\n';
            if (!input)
                std::cout << "Informacao de RAM indisponivel neste host.\n";
#endif
            return 0;
        }
        if (command == "processes")
        {
#ifdef _WIN32
            HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
            if (snapshot == INVALID_HANDLE_VALUE)
                throw std::runtime_error("Lista de processos indisponivel.");
            struct Close
            {
                HANDLE handle;
                ~Close() { CloseHandle(handle); }
            } close{snapshot};
            PROCESSENTRY32W entry{};
            entry.dwSize = sizeof(entry);
            bool next = Process32FirstW(snapshot, &entry) != 0;
            for (unsigned int count = 0; next && count < 256; ++count, next = Process32NextW(snapshot, &entry) != 0)
                std::cout << entry.th32ProcessID << "  " << repl::safeMetadata(utf8(entry.szExeFile)) << '\n';
#else
            listDirectory("/proc", false);
#endif
            return 0;
        }
        if (command == "network")
        {
#ifdef _WIN32
            ULONG bytes = 16384;
            std::vector<unsigned char> buffer(bytes);
            auto *adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.data());
            const ULONG flags=GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_INCLUDE_GATEWAYS;
            ULONG status = GetAdaptersAddresses(AF_UNSPEC, flags, nullptr, adapters, &bytes);
            if (status == ERROR_BUFFER_OVERFLOW && bytes <= 1024 * 1024)
            {
                buffer.resize(bytes);
                adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.data());
                status = GetAdaptersAddresses(AF_UNSPEC, flags, nullptr, adapters, &bytes);
            }
            if (status != NO_ERROR)
                throw std::runtime_error("Interfaces locais indisponiveis.");
            unsigned int count = 0;
            for (auto *adapter = adapters; adapter && count < 128; adapter = adapter->Next, ++count)
            {
                std::cout << repl::safeMetadata(utf8(adapter->FriendlyName)) << (adapter->OperStatus == IfOperStatusUp ? " [ativa]" : " [inativa]") << '\n';
                for (auto *address = adapter->FirstUnicastAddress; address; address = address->Next)
                {
                    char text[INET6_ADDRSTRLEN]{};
                    const auto *socket = address->Address.lpSockaddr;
                    if (socket->sa_family == AF_INET)
                        InetNtopA(AF_INET, &reinterpret_cast<const sockaddr_in *>(socket)->sin_addr, text, sizeof(text));
                    else if (socket->sa_family == AF_INET6)
                        InetNtopA(AF_INET6, &reinterpret_cast<const sockaddr_in6 *>(socket)->sin6_addr, text, sizeof(text));
                    if (*text)
                        std::cout << "  " << text << '\n';
                }
                const auto printAddress=[](const char* label,const SOCKET_ADDRESS& address){
                    if(!address.lpSockaddr)return;
                    char text[INET6_ADDRSTRLEN]{};
                    const auto* socket=address.lpSockaddr;
                    if(socket->sa_family==AF_INET)InetNtopA(AF_INET,&reinterpret_cast<const sockaddr_in*>(socket)->sin_addr,text,sizeof(text));
                    else if(socket->sa_family==AF_INET6)InetNtopA(AF_INET6,&reinterpret_cast<const sockaddr_in6*>(socket)->sin6_addr,text,sizeof(text));
                    if(*text)std::cout<<"  "<<label<<": "<<text<<'\n';
                };
                for(auto* address=adapter->FirstGatewayAddress;address;address=address->Next)printAddress("Gateway",address->Address);
                for(auto* address=adapter->FirstDnsServerAddress;address;address=address->Next)printAddress("DNS",address->Address);
            }
#else
            std::cout << "Interfaces locais: consulta nativa ainda indisponivel neste host.\n";
#endif
            return 0;
        }
        throw std::invalid_argument("Uso: .system <info|cpu|memory|disk|network|processes|ls|dir|tree|cat|open|which> [caminho]");
    }
    int SystemCompanion::external(const std::string &command, const RequestContext &request)
    {
        require(request, Capability::ExecuteProcess);
        if (request.origin != Origin::UserTyped || command.empty() || command.size() > 16000 || command.find_first_of("\r\n") != std::string::npos || command.find('\0') != std::string::npos)
            throw std::runtime_error("Comando externo exige uma unica linha digitada diretamente pelo usuario.");
        return ExternalProcess::interativoShell(command);
    }
}
