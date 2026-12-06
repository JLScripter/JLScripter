#include "std/process/process_module.hpp"

#include "std/process/process_handle.hpp"
#include "std/common/module_utils.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/object.hpp"
#include "runtime/core/function_spec.hpp"
#include "runtime/text/utf8.hpp"
#include "runtime/time/time_runtime.hpp"
#include "diagnostics/runtime_error.hpp"
#include "platform/external_process.hpp"
#include <cmath>
#include <limits>
#include <iostream>

#include <filesystem>
#include <cctype>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <openssl/rand.h>
#include "runtime/files/file_service.hpp"

#ifdef _WIN32
#include <windows.h>
#include <tlhelp32.h>
#else
#include <cerrno>
#include <csignal>
#include <dirent.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace {
    [[noreturn]] void argumentError(const std::string & message) {
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "ProcessArgumentError: " + message, "process");
    }
    void validText(const std::string & text) {
        if (text.find('\0') != std::string::npos ||!jls::utf8::valid(text)) argumentError("programa e argumentos exigem UTF-8 sem NUL.");
    }
    std::string programPath(const std::string & text) {
        validText(text);
        if (text.empty()) argumentError("programa vazio.");
        const auto path = std::filesystem::u8path(text);
        std::error_code error;
        if (path.has_parent_path() || std::filesystem::is_regular_file(path, error)) {
            if (!std::filesystem::is_regular_file(path,
                error)) argumentError("programa inexistente: " + text);
            return std::filesystem::absolute(path).u8string();
        }
        std::vector < std::string > names {
            text
        };
        #ifdef _WIN32
        if (path.extension().empty()) names.insert(names.begin(), text + ".exe");
        #endif
        const auto result = ExternalProcess::localizar(names);
        if (result.empty()) argumentError("programa nao encontrado no PATH: " + text);
        return result;
    }
    std::uint32_t timeoutOption(const Value & options) {
        if (options.tipo != ValueType::OBJECT ||!options.objeto) argumentError("opcoes devem ser objeto.");
        FunctionSpec spec;
        spec.name = "process.options";
        ParameterSpec timeout("timeout", {
            ValueType::NUMBER,
            ValueType::DURATION
            });
        timeout.aliases = {
            "limite"
        };
        timeout.optional(Value::fromNumber(0));
        spec.parameters = {
            timeout
        };
        CallArguments fields;
        for (const auto & entry: options.objeto->itens()) fields.named.emplace(entry);
        const auto duration = TimeRuntime::extrairDuracao(spec.bind(fields)[0], "process.timeout");
        if (duration > std::numeric_limits < std::uint32_t >::max()) argumentError("timeout excede o limite de milissegundos.");
        return static_cast < std::uint32_t >(duration);
    }
    Value resultValue(const ExternalProcessResult & result) {
        if (!result.iniciado) argumentError(result.erro);
        auto object = std::make_shared < Object >();
        for (const auto * name: {
            "saida",
            "output"
            }) object->definir(name, Value::fromString(result.stdoutText));
        for (const auto * name: {
            "erro",
            "error"
            }) object->definir(name, Value::fromString(result.stderrText));
        for (const auto * name: {
            "codigo",
            "code"
            }) object->definir(name, Value::fromNumber(result.exitCode));
        for (const auto * name: {
            "expirou",
            "timedOut"
            }) object->definir(name, Value::fromBoolean(result.timedOut));
        for (const auto * name: {
            "cancelado",
            "cancelled"
            }) object->definir(name, Value::fromBoolean(result.cancelled));
        for (const auto * name: {
            "saidaTruncada",
            "outputTruncated"
            }) object->definir(name, Value::fromBoolean(result.outputTruncated));
        return Value::fromOwnedObject(object);
    }
    Value executeShell(const std::string & command, std::uint32_t timeout = 0) {
        validText(command);
        return resultValue(ExternalProcess::executarShell(command, timeout,
            TimeRuntime::paradaFoiSolicitada));
    }

    std::vector < std::string > argumentosLista(const Value & valor) {
        if (valor.tipo != ValueType::LISTA ||!valor.lista)
        argumentError("exige lista de argumentos.");
        std::vector < std::string > resultado;
        for (const auto & item: valor.lista->valores) {
            if (item.tipo != ValueType::STRING)
            argumentError("cada argumento deve ser texto.");
            validText(item.texto);
            resultado.push_back(item.texto);
        }
        return resultado;
    }

    #ifdef _WIN32
    std::wstring utf16(const std::string & texto) {
        if (texto.empty())
        return {
    };
    const int tamanho = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, texto.data(),
        static_cast < int >(texto.size()), nullptr, 0);
    if (tamanho <= 0)
    throw std::runtime_error("#process recebeu texto UTF-8 inválido.");
    std::wstring resultado(static_cast < std::size_t >(tamanho), '\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, texto.data(),
        static_cast < int >(texto.size()), resultado.data(), tamanho);
    return resultado;
}

std::string utf8(const std::wstring & texto) {
    if (texto.empty())
    return {
};
const int tamanho = WideCharToMultiByte(CP_UTF8, 0, texto.data(), static_cast < int >(texto.size()),
    nullptr, 0, nullptr, nullptr);
std::string resultado(static_cast < std::size_t >(tamanho), '\0');
WideCharToMultiByte(CP_UTF8, 0, texto.data(), static_cast < int >(texto.size()), resultado.data(),
    tamanho, nullptr, nullptr);
return resultado;
}

std::shared_ptr < ProcessHandle > iniciarDireto(const std::string & programa,
    const std::vector < std::string > & argumentos) {
    auto linha = ExternalProcess::commandLineWindows(programa, argumentos);
    STARTUPINFOW inicio {
};
inicio.cb = sizeof(inicio);
PROCESS_INFORMATION processo {
};
const auto executable = utf16(programa);
if (!CreateProcessW(executable.c_str(), linha.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr,
    & inicio, & processo))
throw JLRuntimeError(JLErrorCode::ARGUMENT,
    "ProcessLaunchError: nao foi possivel iniciar '" + programa + "' (Windows " + std::to_string(GetLastError()) + ").",
    "process.iniciar");
CloseHandle(processo.hThread);
return std::make_shared < ProcessHandle >(processo.hProcess, processo.dwProcessId);
}
#else
std::shared_ptr < ProcessHandle > iniciarDireto(const std::string & programa,
    const std::vector < std::string > & argumentos) {
    pid_t pid = fork();
    if (pid < 0)
    throw std::runtime_error("#process.iniciar não conseguiu criar o processo.");
    if (pid == 0) {
        std::vector < char * > argv;
        argv.push_back(const_cast < char * >(programa.c_str()));
        for (const auto & arg: argumentos)
        argv.push_back(const_cast < char * >(arg.c_str()));
        argv.push_back(nullptr);
        execv(programa.c_str(), argv.data());
        _exit(127);
    }
    return std::make_shared < ProcessHandle >(pid);
}
#endif

Value listarProcessos() {
    auto * lista = new List();
    #ifdef _WIN32
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
    throw std::runtime_error("#process.listar falhou ao consultar o sistema.");
    PROCESSENTRY32W item {
};
item.dwSize = sizeof(item);
if (Process32FirstW(snapshot, & item))
do {
    auto * objeto = new Object();
    objeto->definir("pid", Value::fromNumber(item.th32ProcessID));
    objeto->definir("nome", Value::fromString(utf8(item.szExeFile)));
    objeto->definir("name", Value::fromString(utf8(item.szExeFile)));
    lista->adicionar(Value::fromObject(objeto));
} while (Process32NextW(snapshot, & item));
CloseHandle(snapshot);
#else
DIR * proc = opendir("/proc");
if (!proc)
throw std::runtime_error("#process.listar não conseguiu abrir /proc.");
while (dirent * item = readdir(proc)) {
    if (!std::isdigit(static_cast < unsigned char >(item->d_name[0])))
    continue;
    std::ifstream nome(std::string("/proc/") + item->d_name + "/comm");
    std::string texto;
    std::getline(nome, texto);
    auto * objeto = new Object();
    objeto->definir("pid", Value::fromNumber(std::stod(item->d_name)));
    objeto->definir("nome", Value::fromString(texto));
    objeto->definir("name", Value::fromString(texto));
    lista->adicionar(Value::fromObject(objeto));
}
closedir(proc);
#endif
return Value::fromLista(lista);
}

bool processoExiste(std::uint64_t pid) {
    #ifdef _WIN32
    HANDLE processo = OpenProcess(SYNCHRONIZE, FALSE, static_cast < DWORD >(pid));
    if (!processo)
    return false;
    const bool existe = WaitForSingleObject(processo, 0) == WAIT_TIMEOUT;
    CloseHandle(processo);
    return existe;
    #else
    return pid > 0 &&(kill(static_cast < pid_t >(pid), 0) == 0 || errno == EPERM);
    #endif
}
}

Module * ProcessModule::criar() {
    auto * modulo = new Module("process");
    modulo->definirNativo("executar", [](const std::vector < Value > & a) {
        ModuleUtils::quantidade(a, 1, 3, "process.executar");
            const auto program = ModuleUtils::texto(a, 0, "process.executar");
            if (a.size() == 1) {
                std::cerr << "Aviso: process.executar(texto) esta obsoleto; use process.shell(texto) ou process.executar(programa, argumentos).\n";
                return executeShell(program);
            }
            const auto args = argumentosLista(a[1]);
            const auto timeout = a.size() == 3?timeoutOption(a[2]): 0;
            return resultValue(ExternalProcess::executar(programPath(program), args, timeout,
                TimeRuntime::paradaFoiSolicitada));
        });
    modulo->definirNativo("shell", [](const std::vector < Value > & a) {
        ModuleUtils::quantidade(a, 1, 2, "process.shell");
            return executeShell(ModuleUtils::texto(a, 0, "process.shell"),
                a.size() == 2?timeoutOption(a[1]): 0);
        });
    modulo->definirNativo("iniciar", [](const std::vector < Value > & a) {
        ModuleUtils::quantidade(a, 1, 2, "process.iniciar");
            const std::vector < std::string > argumentos = a.size() == 2?argumentosLista(a[1]): std::vector < std::string > {
        };
        return Value::fromNative(iniciarDireto(programPath(ModuleUtils::texto(a, 0,
            "process.iniciar")), argumentos));
    });
modulo->definirNativo("listar", [](const std::vector < Value > & a) {
    ModuleUtils::quantidade(a, 0, 0, "process.listar"); return listarProcessos();
    });
modulo->definirNativo("existe", [](const std::vector < Value > & a) {
    ModuleUtils::quantidade(a, 1, 1, "process.existe");
        const double pid = ModuleUtils::numero(a, 0, "process.existe");
        #ifdef _WIN32
        constexpr auto maxPid = std::numeric_limits < DWORD >::max();
        #else
        constexpr auto maxPid = std::numeric_limits < pid_t >::max();
        #endif
        if (!std::isfinite(pid) || pid <= 0 || pid != std::floor(pid) || pid > static_cast < double >(maxPid)) argumentError("PID invalido.");
        return Value::fromBoolean(processoExiste(static_cast < std::uint64_t >(pid)));
    });
    modulo->definirNativo("executarCodigo", [](const std::vector<Value>& a) {
        ModuleUtils::quantidade(a, 2, 3, "process.executarCodigo");
        const auto lang = ModuleUtils::texto(a,0,"process.executarCodigo");
        const auto code = ModuleUtils::texto(a,1,"process.executarCodigo");
        if (code.size() > 2*1024*1024 || code.find('\0') != std::string::npos) argumentError("codigo excede limite ou contem NUL");
        const auto timeout = a.size()==3 ? timeoutOption(a[2]) : 30000;
        if (timeout == 0 || timeout > 300000) argumentError("timeout deve estar entre 1 e 300000 ms");
        std::string executable, extension;
        if (lang=="jls") { executable="jls"; extension=".jls"; }
        else if (lang=="python") { executable="python"; extension=".py"; }
        else if (lang=="javascript") { executable="node"; extension=".js"; }
        else argumentError("linguagem desconhecida; use jls, python ou javascript");
        // Prefer the actual interpreter under development to an older PATH installation.
        std::string program;
        if(lang=="jls") {
            std::filesystem::path self;
#ifdef _WIN32
            std::vector<wchar_t> buf(32768);
            const auto length=GetModuleFileNameW(nullptr,buf.data(),static_cast<DWORD>(buf.size()));
            if(length>0&&length<buf.size())self=std::filesystem::path(std::wstring(buf.data(),length));
#elif defined(__linux__)
            std::error_code ec;self=std::filesystem::read_symlink("/proc/self/exe",ec);
#endif
            if(self.stem()=="jls" && !std::filesystem::exists(self.string()+".app") && !std::filesystem::exists(self.parent_path()/"jls.app"))program=self.u8string();
        }
        if(program.empty())program=programPath(executable);
        unsigned char random[16];
        if (RAND_bytes(random,sizeof random)!=1) argumentError("falha ao criar identificador");
        std::string id="jls-code-";
        for (auto c:random) { id += "0123456789abcdef"[c>>4]; id += "0123456789abcdef"[c&15]; }
        const auto dir=std::filesystem::temp_directory_path()/id;
        if (!std::filesystem::create_directory(dir)) argumentError("diretorio temporario ja existe");
        struct Cleanup { std::filesystem::path dir; ~Cleanup(){std::error_code e; std::filesystem::remove_all(dir,e);} } cleanup{dir};
        const auto file=dir/("main"+extension);
        jls::files::FileService::local().atomicWrite(file.u8string(),code);
        std::vector<std::string> argv;
        if (lang=="jls") argv.push_back("run");
        argv.push_back(file.u8string());
        return resultValue(ExternalProcess::executar(program,argv,timeout,TimeRuntime::paradaFoiSolicitada));
    });
    modulo->definirAliasNativo("runCode", "executarCodigo");
modulo->definirAliasNativo("comandoShell", "shell");
modulo->definirAliasNativo("run", "executar");
modulo->definirAliasNativo("start", "iniciar");
modulo->definirAliasNativo("list", "listar");
modulo->definirAliasNativo("exists", "existe");
return modulo;
}
