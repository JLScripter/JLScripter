#include "std/process/process_module.hpp"

#include "std/process/process_handle.hpp"
#include "std/common/module_utils.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/object.hpp"

#include <filesystem>
#include <cctype>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>

#ifdef _WIN32
#include <tlhelp32.h>
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <dirent.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace
{
struct ResultadoComando { std::string saida; std::string erro; int codigo = 0; };

Value resultadoValor(const ResultadoComando &r)
{
    auto *objeto = new Object();
    objeto->definir("saida", Value::fromString(r.saida));
    objeto->definir("output", Value::fromString(r.saida));
    objeto->definir("erro", Value::fromString(r.erro));
    objeto->definir("error", Value::fromString(r.erro));
    objeto->definir("codigo", Value::fromNumber(r.codigo));
    objeto->definir("code", Value::fromNumber(r.codigo));
    return Value::fromObject(objeto);
}

std::vector<std::string> argumentosLista(const Value &valor)
{
    if (valor.tipo != ValueType::LISTA || !valor.lista)
        throw std::runtime_error("ArgumentError: #process.iniciar exige uma lista de argumentos.");
    std::vector<std::string> resultado;
    for (const auto &item : valor.lista->valores)
    {
        if (item.tipo != ValueType::STRING) throw std::runtime_error("ArgumentError: cada argumento de #process.iniciar deve ser texto.");
        resultado.push_back(item.texto);
    }
    return resultado;
}

#ifdef _WIN32
std::wstring utf16(const std::string &texto)
{
    if (texto.empty()) return {};
    const int tamanho = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, texto.data(), static_cast<int>(texto.size()), nullptr, 0);
    if (tamanho <= 0) throw std::runtime_error("#process recebeu texto UTF-8 inválido.");
    std::wstring resultado(static_cast<std::size_t>(tamanho), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, texto.data(), static_cast<int>(texto.size()), resultado.data(), tamanho);
    return resultado;
}

std::string utf8(const std::wstring &texto)
{
    if (texto.empty()) return {};
    const int tamanho = WideCharToMultiByte(CP_UTF8, 0, texto.data(), static_cast<int>(texto.size()), nullptr, 0, nullptr, nullptr);
    std::string resultado(static_cast<std::size_t>(tamanho), '\0');
    WideCharToMultiByte(CP_UTF8, 0, texto.data(), static_cast<int>(texto.size()), resultado.data(), tamanho, nullptr, nullptr);
    return resultado;
}

std::wstring citarWindows(const std::wstring &argumento)
{
    if (argumento.find_first_of(L" \t\"") == std::wstring::npos) return argumento;
    std::wstring saida = L"\"";
    std::size_t barras = 0;
    for (wchar_t c : argumento)
    {
        if (c == L'\\') { ++barras; continue; }
        if (c == L'"') { saida.append(barras * 2 + 1, L'\\'); saida.push_back(L'"'); barras = 0; continue; }
        saida.append(barras, L'\\'); barras = 0; saida.push_back(c);
    }
    saida.append(barras * 2, L'\\');
    saida.push_back(L'"');
    return saida;
}

std::string lerHandle(HANDLE handle)
{
    std::string saida;
    char buffer[8192]; DWORD lidos = 0;
    while (ReadFile(handle, buffer, sizeof(buffer), &lidos, nullptr) && lidos > 0) saida.append(buffer, buffer + lidos);
    CloseHandle(handle);
    return saida;
}

ResultadoComando executarShell(const std::string &comando)
{
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE saidaLeitura = nullptr, saidaEscrita = nullptr, erroLeitura = nullptr, erroEscrita = nullptr;
    if (!CreatePipe(&saidaLeitura, &saidaEscrita, &sa, 0) || !CreatePipe(&erroLeitura, &erroEscrita, &sa, 0))
        throw std::runtime_error("#process.executar não conseguiu criar os pipes.");
    SetHandleInformation(saidaLeitura, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(erroLeitura, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW inicio{}; inicio.cb = sizeof(inicio); inicio.dwFlags = STARTF_USESTDHANDLES;
    inicio.hStdOutput = saidaEscrita; inicio.hStdError = erroEscrita; inicio.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION processo{};
    std::wstring linha = L"cmd.exe /D /S /C \"" + utf16(comando) + L"\"";
    if (!CreateProcessW(nullptr, linha.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &inicio, &processo))
    {
        CloseHandle(saidaLeitura); CloseHandle(saidaEscrita); CloseHandle(erroLeitura); CloseHandle(erroEscrita);
        throw std::runtime_error("#process.executar não conseguiu iniciar cmd.exe (erro " + std::to_string(GetLastError()) + ").");
    }
    CloseHandle(saidaEscrita); CloseHandle(erroEscrita); CloseHandle(processo.hThread);
    std::string saida, erro;
    std::thread leitorSaida([&] { saida = lerHandle(saidaLeitura); });
    std::thread leitorErro([&] { erro = lerHandle(erroLeitura); });
    WaitForSingleObject(processo.hProcess, INFINITE);
    DWORD codigo = 0; GetExitCodeProcess(processo.hProcess, &codigo); CloseHandle(processo.hProcess);
    leitorSaida.join(); leitorErro.join();
    return {saida, erro, static_cast<int>(codigo)};
}

std::shared_ptr<ProcessHandle> iniciarDireto(const std::string &programa, const std::vector<std::string> &argumentos)
{
    std::wstring linha = citarWindows(utf16(programa));
    for (const auto &argumento : argumentos) linha += L" " + citarWindows(utf16(argumento));
    STARTUPINFOW inicio{}; inicio.cb = sizeof(inicio);
    PROCESS_INFORMATION processo{};
    if (!CreateProcessW(nullptr, linha.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &inicio, &processo))
        throw std::runtime_error("#process.iniciar não conseguiu abrir '" + programa + "' (erro " + std::to_string(GetLastError()) + ").");
    CloseHandle(processo.hThread);
    return std::make_shared<ProcessHandle>(processo.hProcess, processo.dwProcessId);
}
#else
std::string lerFd(int fd)
{
    std::string saida; char buffer[8192]; ssize_t lidos;
    while ((lidos = read(fd, buffer, sizeof(buffer))) > 0) saida.append(buffer, buffer + lidos);
    close(fd); return saida;
}

ResultadoComando executarShell(const std::string &comando)
{
    int saidaPipe[2], erroPipe[2];
    if (pipe(saidaPipe) || pipe(erroPipe)) throw std::runtime_error("#process.executar não conseguiu criar os pipes.");
    pid_t pid = fork();
    if (pid < 0) throw std::runtime_error("#process.executar não conseguiu criar o processo.");
    if (pid == 0)
    {
        dup2(saidaPipe[1], STDOUT_FILENO); dup2(erroPipe[1], STDERR_FILENO);
        close(saidaPipe[0]); close(saidaPipe[1]); close(erroPipe[0]); close(erroPipe[1]);
        execl("/bin/sh", "sh", "-c", comando.c_str(), static_cast<char *>(nullptr)); _exit(127);
    }
    close(saidaPipe[1]); close(erroPipe[1]);
    std::string saida, erro;
    std::thread leitorSaida([&] { saida = lerFd(saidaPipe[0]); });
    std::thread leitorErro([&] { erro = lerFd(erroPipe[0]); });
    int status = 0; waitpid(pid, &status, 0); leitorSaida.join(); leitorErro.join();
    return {saida, erro, WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status)};
}

std::shared_ptr<ProcessHandle> iniciarDireto(const std::string &programa, const std::vector<std::string> &argumentos)
{
    pid_t pid = fork();
    if (pid < 0) throw std::runtime_error("#process.iniciar não conseguiu criar o processo.");
    if (pid == 0)
    {
        std::vector<char *> argv; argv.push_back(const_cast<char *>(programa.c_str()));
        for (const auto &arg : argumentos) argv.push_back(const_cast<char *>(arg.c_str()));
        argv.push_back(nullptr); execvp(programa.c_str(), argv.data()); _exit(127);
    }
    return std::make_shared<ProcessHandle>(pid);
}
#endif

Value listarProcessos()
{
    auto *lista = new List();
#ifdef _WIN32
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) throw std::runtime_error("#process.listar falhou ao consultar o sistema.");
    PROCESSENTRY32W item{}; item.dwSize = sizeof(item);
    if (Process32FirstW(snapshot, &item)) do
    {
        auto *objeto = new Object();
        objeto->definir("pid", Value::fromNumber(item.th32ProcessID));
        objeto->definir("nome", Value::fromString(utf8(item.szExeFile)));
        objeto->definir("name", Value::fromString(utf8(item.szExeFile)));
        lista->adicionar(Value::fromObject(objeto));
    } while (Process32NextW(snapshot, &item));
    CloseHandle(snapshot);
#else
    DIR *proc = opendir("/proc");
    if (!proc) throw std::runtime_error("#process.listar não conseguiu abrir /proc.");
    while (dirent *item = readdir(proc))
    {
        if (!std::isdigit(static_cast<unsigned char>(item->d_name[0]))) continue;
        std::ifstream nome(std::string("/proc/") + item->d_name + "/comm"); std::string texto; std::getline(nome, texto);
        auto *objeto = new Object(); objeto->definir("pid", Value::fromNumber(std::stod(item->d_name))); objeto->definir("nome", Value::fromString(texto));
        lista->adicionar(Value::fromObject(objeto));
    }
    closedir(proc);
#endif
    return Value::fromLista(lista);
}

bool processoExiste(std::uint64_t pid)
{
#ifdef _WIN32
    HANDLE processo = OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(pid));
    if (!processo) return false;
    const bool existe = WaitForSingleObject(processo, 0) == WAIT_TIMEOUT; CloseHandle(processo); return existe;
#else
    return pid > 0 && (kill(static_cast<pid_t>(pid), 0) == 0 || errno == EPERM);
#endif
}
}

Module *ProcessModule::criar()
{
    auto *modulo = new Module("process");
    modulo->definirNativo("executar", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "process.executar");
        return resultadoValor(executarShell(ModuleUtils::texto(a, 0, "process.executar")));
    });
    modulo->definirNativo("iniciar", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 2, "process.iniciar");
        const std::vector<std::string> argumentos = a.size() == 2 ? argumentosLista(a[1]) : std::vector<std::string>{};
        return Value::fromNative(iniciarDireto(ModuleUtils::texto(a, 0, "process.iniciar"), argumentos));
    });
    modulo->definirNativo("listar", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 0, 0, "process.listar"); return listarProcessos();
    });
    modulo->definirNativo("existe", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "process.existe");
        const double pid = ModuleUtils::numero(a, 0, "process.existe");
        if (pid <= 0 || pid != static_cast<std::uint64_t>(pid)) throw std::runtime_error("ArgumentError: PID inválido em #process.existe.");
        return Value::fromBoolean(processoExiste(static_cast<std::uint64_t>(pid)));
    });
    modulo->definirAliasNativo("run", "executar");
    modulo->definirAliasNativo("start", "iniciar");
    modulo->definirAliasNativo("list", "listar");
    modulo->definirAliasNativo("exists", "existe");
    return modulo;
}
