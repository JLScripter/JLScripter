#include "platform/external_process.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <thread>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace
{
    constexpr size_t limiteSaidaProcesso = 1024 * 1024;
#ifdef _WIN32
    std::wstring paraWide(const std::string &texto)
    {
        if (texto.empty())
            return {};
        const int tamanho = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, texto.data(), static_cast<int>(texto.size()), nullptr, 0);
        if (tamanho <= 0)
            throw std::invalid_argument("ProcessArgumentError: UTF-8 invalido.");
        std::wstring resultado(static_cast<size_t>(tamanho), L'\0');
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, texto.data(), static_cast<int>(texto.size()), resultado.data(), tamanho);
        return resultado;
    }

    std::wstring escaparArgumentoWindows(const std::wstring &argumento)
    {
        if (argumento.empty())
            return L"\"\"";
        if (argumento.find_first_of(L" \t\n\v\"") == std::wstring::npos)
            return argumento;

        std::wstring saida = L"\"";
        size_t barras = 0;
        for (wchar_t caractere : argumento)
        {
            if (caractere == L'\\')
            {
                ++barras;
                continue;
            }
            if (caractere == L'\"')
            {
                saida.append(barras * 2 + 1, L'\\');
                saida.push_back(L'\"');
                barras = 0;
                continue;
            }
            saida.append(barras, L'\\');
            barras = 0;
            saida.push_back(caractere);
        }
        saida.append(barras * 2, L'\\');
        saida.push_back(L'\"');
        return saida;
    }
#endif

    std::string pathEnvironment()
    {
#ifdef _WIN32
        const auto size = GetEnvironmentVariableW(L"PATH", nullptr, 0);
        if (!size) return {};
        std::wstring path(size, L'\0');
        const auto written = GetEnvironmentVariableW(L"PATH", path.data(), size);
        if (!written || written >= size) return {};
        path.resize(written);
        return fs::path(path).u8string();
#else
        const char* path = std::getenv("PATH");
        return path ? path : "";
#endif
    }

    std::vector<std::string> dividirPath(const std::string& valor)
    {
        std::vector<std::string> partes;
#ifdef _WIN32
        constexpr char separador = ';';
#else
        constexpr char separador = ':';
#endif
        std::string atual;
        for (char c : valor)
        {
            if (c == separador)
            {
                if (!atual.empty())
                    partes.push_back(atual);
                atual.clear();
            }
            else
                atual.push_back(c);
        }
        if (!atual.empty())
            partes.push_back(atual);
        return partes;
    }
}

std::string ExternalProcess::localizar(
    const std::vector<std::string> &nomes,
    const std::vector<std::string> &candidatosExtras)
{
    std::error_code ec;
    for (const auto &candidato : candidatosExtras)
    {
        if (!candidato.empty() && fs::is_regular_file(fs::u8path(candidato), ec))
            return fs::absolute(fs::u8path(candidato), ec).u8string();
        ec.clear();
    }

    for (auto pasta : dividirPath(pathEnvironment()))
    {
        if (pasta.size() > 1 && pasta.front() == '"' && pasta.back() == '"')
            pasta = pasta.substr(1, pasta.size() - 2);
        if (pasta.empty()) continue;
        for (const auto &nome : nomes)
        {
            const fs::path candidato = fs::u8path(pasta) / fs::u8path(nome);
            if (fs::is_regular_file(candidato, ec))
                return fs::absolute(candidato, ec).u8string();
            ec.clear();
#ifdef _WIN32
            if (!fs::u8path(nome).has_extension()) {
                auto exe = fs::u8path(pasta) / fs::u8path(nome + ".exe");
                if (fs::is_regular_file(exe, ec)) return fs::absolute(exe, ec).u8string();
                ec.clear();
            }
#endif
        }
    }
    return {};
}

#ifdef _WIN32
std::wstring ExternalProcess::commandLineWindows(const std::string& program,const std::vector<std::string>& args) {
    auto line=escaparArgumentoWindows(paraWide(program));
    for(const auto& arg:args) line+=L" "+escaparArgumentoWindows(paraWide(arg));
    return line;
}
#endif

ExternalProcessResult ExternalProcess::executar(
    const std::string &executavel,
    const std::vector<std::string> &argumentos,
    std::uint32_t timeoutMs,
    const std::function<bool()> &cancelled)
{
    return capturar(executavel,argumentos,timeoutMs,cancelled,false);
}

ExternalProcessResult ExternalProcess::executarShell(
    const std::string &comando,std::uint32_t timeoutMs,
    const std::function<bool()> &cancelled)
{
#ifdef _WIN32
    std::wstring directory(32768,L'\0');
    const auto length=GetSystemDirectoryW(directory.data(),static_cast<UINT>(directory.size()));
    if(!length || length>=directory.size()) {
        ExternalProcessResult result;
        result.erro="Nao foi possivel localizar o interpretador de comandos do Windows.";
        return result;
    }
    directory.resize(length);
    const auto program=(fs::path(directory)/L"cmd.exe").u8string();
    return capturar(program,{comando},timeoutMs,cancelled,true);
#else
    return capturar("/bin/sh",{"-c",comando},timeoutMs,cancelled,true);
#endif
}

ExternalProcessResult ExternalProcess::capturar(
    const std::string &executavel,const std::vector<std::string> &argumentos,
    std::uint32_t timeoutMs,const std::function<bool()> &cancelled,bool shell)
{
    ExternalProcessResult resultado;
    if (executavel.empty())
    {
        resultado.erro = "Executável externo não informado.";
        return resultado;
    }
    if(executavel.find('\0')!=std::string::npos || std::any_of(argumentos.begin(),argumentos.end(),[](const auto& value){return value.find('\0')!=std::string::npos;})) {
        resultado.erro="ProcessArgumentError: NUL em programa ou argumentos.";
        return resultado;
    }

#ifdef _WIN32
    // Validate/convert before allocating any handles.
    const std::wstring programaWide = paraWide(executavel);
    // cmd /S /C removes the outer pair of quotes. Its command body must
    // retain the inner quotes verbatim, rather than receive CRT argv escaping.
    // Only the explicit executarShell path selects this protocol.
    std::wstring linha=shell
        ? escaparArgumentoWindows(programaWide)+L" /D /S /C \""+paraWide(argumentos.at(0))+L"\""
        : commandLineWindows(executavel,argumentos);
    SECURITY_ATTRIBUTES seguranca{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    HANDLE saidaLeitura = nullptr, saidaEscrita = nullptr;
    HANDLE erroLeitura = nullptr, erroEscrita = nullptr;
    if (!CreatePipe(&saidaLeitura, &saidaEscrita, &seguranca, 0) ||
        !SetHandleInformation(saidaLeitura, HANDLE_FLAG_INHERIT, 0) ||
        !CreatePipe(&erroLeitura, &erroEscrita, &seguranca, 0) ||
        !SetHandleInformation(erroLeitura, HANDLE_FLAG_INHERIT, 0))
    {
        if (saidaLeitura)
            CloseHandle(saidaLeitura);
        if (saidaEscrita)
            CloseHandle(saidaEscrita);
        if (erroLeitura)
            CloseHandle(erroLeitura);
        if (erroEscrita)
            CloseHandle(erroEscrita);
        resultado.erro = "Falha ao criar canais para o processo externo.";
        return resultado;
    }

    STARTUPINFOW inicio{};
    inicio.cb = sizeof(inicio);
    inicio.dwFlags = STARTF_USESTDHANDLES;
    inicio.hStdOutput = saidaEscrita;
    inicio.hStdError = erroEscrita;
    inicio.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION processo{};

    std::vector<wchar_t> buffer(linha.begin(), linha.end());
    buffer.push_back(L'\0');

    const BOOL criado = CreateProcessW(
        programaWide.c_str(), buffer.data(), nullptr, nullptr, TRUE,
        CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, nullptr, &inicio, &processo);
    const DWORD createError=GetLastError();
    CloseHandle(saidaEscrita);
    CloseHandle(erroEscrita);
    if (!criado)
    {
        CloseHandle(saidaLeitura);
        CloseHandle(erroLeitura);
        resultado.erro = "Não foi possível iniciar o processo externo (Windows " +
                         std::to_string(createError) + ").";
        return resultado;
    }
    resultado.iniciado = true;
    HANDLE job=CreateJobObjectW(nullptr,nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if(job && (!SetInformationJobObject(job,JobObjectExtendedLimitInformation,&limits,sizeof(limits)) || !AssignProcessToJobObject(job,processo.hProcess))) { CloseHandle(job); job=nullptr; }
    ResumeThread(processo.hThread);

    auto ler = [&](HANDLE canal, std::string &destino)
    {
        DWORD disponivel = 0;
        // Bound each poll so a continuously writing child cannot starve timeout/cancel.
        for(std::size_t chunk=0; chunk<256 && PeekNamedPipe(canal, nullptr, 0, nullptr, &disponivel, nullptr) && disponivel > 0; ++chunk)
        {
            char bufferLocal[4096];
            DWORD lidos = 0;
            if (!ReadFile(canal, bufferLocal, sizeof(bufferLocal), &lidos, nullptr) || lidos == 0)
                break;
            const size_t restante = destino.size() < limiteSaidaProcesso
                                        ? limiteSaidaProcesso - destino.size()
                                        : 0;
            destino.append(bufferLocal, std::min<size_t>(restante, lidos));
            if (static_cast<size_t>(lidos) > restante)
                resultado.outputTruncated = true;
            disponivel = 0;
        }
    };

    const auto comeco = std::chrono::steady_clock::now();
    while (true)
    {
        ler(saidaLeitura, resultado.stdoutText);
        ler(erroLeitura, resultado.stderrText);
        const DWORD espera = WaitForSingleObject(processo.hProcess, 20);
        if (espera == WAIT_OBJECT_0)
            break;
        const auto decorrido = std::chrono::duration_cast<std::chrono::milliseconds>(
                                   std::chrono::steady_clock::now() - comeco)
                                   .count();
        const bool stop=cancelled && cancelled();
        if (stop || (timeoutMs > 0 && decorrido >= timeoutMs))
        {
            if(job) TerminateJobObject(job,stop?130:124);
            else TerminateProcess(processo.hProcess,stop?130:124);
            WaitForSingleObject(processo.hProcess, INFINITE);
            resultado.timedOut = !stop;
            resultado.cancelled=stop;
            resultado.erro = "Processo externo excedeu o timeout de " + std::to_string(timeoutMs) + " ms.";
            break;
        }
    }
    ler(saidaLeitura, resultado.stdoutText);
    ler(erroLeitura, resultado.stderrText);
    DWORD codigo = 0;
    if (GetExitCodeProcess(processo.hProcess, &codigo))
        resultado.exitCode = static_cast<int>(codigo);
    CloseHandle(saidaLeitura);
    CloseHandle(erroLeitura);
    CloseHandle(processo.hThread);
    CloseHandle(processo.hProcess);
    if(job) {
        // Successful programs may deliberately launch an independent child.
        if(!resultado.timedOut && !resultado.cancelled) {
            limits.BasicLimitInformation.LimitFlags=0;
            SetInformationJobObject(job,JobObjectExtendedLimitInformation,&limits,sizeof(limits));
        }
        CloseHandle(job);
    }
#else
    (void)shell; // POSIX sh receives its command as a separate -c argument.
    int saida[2]={-1,-1}, erro[2]={-1,-1};
    if (pipe(saida) != 0 || pipe(erro) != 0)
    {
        for(auto fd:{saida[0],saida[1],erro[0],erro[1]}) if(fd>=0) close(fd);
        resultado.erro = "Falha ao criar canais para o processo externo.";
        return resultado;
    }
    int startup[2];
    if(pipe(startup)!=0) {
        for(auto fd:{saida[0],saida[1],erro[0],erro[1]})close(fd);
        resultado.erro="Falha ao criar canal de inicializacao."; return resultado;
    }
    fcntl(startup[1],F_SETFD,FD_CLOEXEC);
    std::vector<char*> argv;
    argv.push_back(const_cast<char*>(executavel.c_str()));
    for(const auto& arg:argumentos)argv.push_back(const_cast<char*>(arg.c_str()));
    argv.push_back(nullptr);
    const pid_t pid = fork();
    if (pid == 0)
    {
        close(startup[0]);
        setpgid(0,0);
        dup2(saida[1], STDOUT_FILENO);
        dup2(erro[1], STDERR_FILENO);
        close(saida[0]);
        close(saida[1]);
        close(erro[0]);
        close(erro[1]);
        execv(executavel.c_str(), argv.data());
        const int failure=errno;
        const auto written=write(startup[1],&failure,sizeof(failure)); (void)written;
        _exit(127);
    }
    close(startup[1]);
    close(saida[1]);
    close(erro[1]);
    if (pid < 0)
    {
        close(saida[0]);
        close(erro[0]);
        close(startup[0]);
        resultado.erro = "Falha ao iniciar o processo externo.";
        return resultado;
    }
    int execError=0;ssize_t readResult;
    do { readResult=read(startup[0],&execError,sizeof(execError)); } while(readResult<0 && errno==EINTR);
    close(startup[0]);
    if(readResult!=0) {
        close(saida[0]);close(erro[0]);
        int status;while(waitpid(pid,&status,0)<0 && errno==EINTR){}
        resultado.erro="Falha ao executar o programa (errno "+std::to_string(execError)+")."; return resultado;
    }
    resultado.iniciado = true;
    setpgid(pid,pid);
    fcntl(saida[0], F_SETFL, O_NONBLOCK);
    fcntl(erro[0], F_SETFL, O_NONBLOCK);
    const auto comeco = std::chrono::steady_clock::now();
    int estado = 0;
    auto ler = [&](int canal, std::string &destino)
    {
        char bufferLocal[4096];
        ssize_t lidos = 0;
        for(std::size_t chunk=0;chunk<256 && (lidos = read(canal, bufferLocal, sizeof(bufferLocal))) > 0;++chunk)
        {
            const size_t restante = destino.size() < limiteSaidaProcesso
                                        ? limiteSaidaProcesso - destino.size()
                                        : 0;
            destino.append(bufferLocal, std::min<size_t>(restante, static_cast<size_t>(lidos)));
            if (static_cast<size_t>(lidos) > restante)
                resultado.outputTruncated = true;
        }
    };
    while (true)
    {
        const auto waited=waitpid(pid,&estado,WNOHANG);
        if(waited==pid) break;
        if(waited<0) { if(errno==EINTR) continue; resultado.erro="Falha ao aguardar processo."; break; }
        ler(saida[0], resultado.stdoutText);
        ler(erro[0], resultado.stderrText);
        const auto decorrido = std::chrono::duration_cast<std::chrono::milliseconds>(
                                   std::chrono::steady_clock::now() - comeco)
                                   .count();
        const bool stop=cancelled && cancelled();
        if (stop || (timeoutMs > 0 && decorrido >= timeoutMs))
        {
            kill(-pid, SIGKILL);
            while(waitpid(pid, &estado, 0)<0 && errno==EINTR) {}
            resultado.timedOut = !stop;
            resultado.cancelled=stop;
            resultado.erro = "Processo externo excedeu o timeout de " + std::to_string(timeoutMs) + " ms.";
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    ler(saida[0], resultado.stdoutText);
    ler(erro[0], resultado.stderrText);
    close(saida[0]);
    close(erro[0]);
    if (WIFEXITED(estado))
        resultado.exitCode = WEXITSTATUS(estado);
    else if(WIFSIGNALED(estado)) resultado.exitCode=128+WTERMSIG(estado);
#endif
    if(resultado.timedOut) resultado.exitCode=124;
    if(resultado.cancelled) { resultado.exitCode=130; resultado.erro="Processo externo cancelado."; }
    return resultado;
}

namespace
{
#ifdef _WIN32
    BOOL WINAPI foregroundControl(DWORD event)
    {
        return event == CTRL_C_EVENT || event == CTRL_BREAK_EVENT;
    }

    int foregroundWindows(const std::wstring& program, std::wstring line)
    {
        const HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
        DWORD mode = 0;
        const bool console = GetConsoleMode(input, &mode) != 0;
        if (console)
            SetConsoleMode(input, (mode | ENABLE_PROCESSED_INPUT | ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT | ENABLE_EXTENDED_FLAGS)
                & ~(ENABLE_VIRTUAL_TERMINAL_INPUT | ENABLE_QUICK_EDIT_MODE));
        const bool handler = SetConsoleCtrlHandler(foregroundControl, TRUE) != 0;
        struct Restore
        {
            HANDLE input;
            DWORD mode;
            bool console, handler;
            ~Restore()
            {
                if (handler) SetConsoleCtrlHandler(foregroundControl, FALSE);
                if (console) SetConsoleMode(input, mode);
            }
        } restore{input, mode, console, handler};

        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION process{};
        if (!CreateProcessW(program.c_str(), line.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &startup, &process))
            throw std::runtime_error("Nao foi possivel iniciar o programa (Windows " + std::to_string(GetLastError()) + ").");
        CloseHandle(process.hThread);
        const auto waited = WaitForSingleObject(process.hProcess, INFINITE);
        DWORD code = 1;
        const bool finished = waited == WAIT_OBJECT_0 && GetExitCodeProcess(process.hProcess, &code);
        CloseHandle(process.hProcess);
        if (!finished) throw std::runtime_error("Nao foi possivel aguardar o programa.");
        return code == 0xc000013aU ? 130 : static_cast<int>(code);
    }
#else
    int foregroundPosix(const std::string& program, const std::vector<std::string>& arguments)
    {
        std::vector<char*> argv;
        argv.reserve(arguments.size() + 2);
        argv.push_back(const_cast<char*>(program.c_str()));
        for (const auto& item : arguments) argv.push_back(const_cast<char*>(item.c_str()));
        argv.push_back(nullptr);

        struct termios mode{};
        const bool console = tcgetattr(STDIN_FILENO, &mode) == 0;
        if (console)
        {
            auto cooked = mode;
            cooked.c_lflag |= ICANON | ECHO | ISIG;
            cooked.c_iflag |= ICRNL;
            tcsetattr(STDIN_FILENO, TCSANOW, &cooked);
        }
        struct sigaction ignore{}, previous{};
        ignore.sa_handler = SIG_IGN;
        sigemptyset(&ignore.sa_mask);
        const bool handler = sigaction(SIGINT, &ignore, &previous) == 0;
        struct Restore
        {
            struct termios mode;
            struct sigaction previous;
            bool console, handler;
            ~Restore()
            {
                if (handler) sigaction(SIGINT, &previous, nullptr);
                if (console) tcsetattr(STDIN_FILENO, TCSANOW, &mode);
            }
        } restore{mode, previous, console, handler};

        const pid_t child = fork();
        if (child < 0) throw std::runtime_error("Nao foi possivel criar o processo.");
        if (!child)
        {
            signal(SIGINT, SIG_DFL);
            execvp(program.c_str(), argv.data());
            _exit(errno == ENOENT ? 127 : 126);
        }
        int status = 0;
        pid_t result;
        do { result = waitpid(child, &status, 0); } while (result < 0 && errno == EINTR);
        if (result < 0) throw std::runtime_error("Nao foi possivel aguardar o programa.");
        return WIFEXITED(status) ? WEXITSTATUS(status) : WIFSIGNALED(status) ? 128 + WTERMSIG(status) : 1;
    }
#endif
}

int ExternalProcess::interativo(const std::string& programa, const std::vector<std::string>& argumentos)
{
#ifdef _WIN32
    return foregroundWindows(paraWide(programa), commandLineWindows(programa, argumentos));
#else
    return foregroundPosix(programa, argumentos);
#endif
}

int ExternalProcess::interativoShell(const std::string& comando)
{
    if (comando.empty() || comando.size() > 16000 ||
        comando.find_first_of("\r\n") != std::string::npos || comando.find('\0') != std::string::npos)
        throw std::invalid_argument("Informe uma unica linha de comando de ate 16000 bytes.");
#ifdef _WIN32
    wchar_t directory[MAX_PATH]{};
    const UINT size = GetSystemDirectoryW(directory, MAX_PATH);
    if (!size || size >= MAX_PATH) throw std::runtime_error("Diretorio do sistema indisponivel.");
    const auto shell = (fs::path(directory) / L"cmd.exe").wstring();
    return foregroundWindows(shell, L"\"" + shell + L"\" /D /S /C \"" + paraWide(comando) + L"\"");
#else
#ifdef __ANDROID__
    const char* root = std::getenv("PREFIX");
    const auto termux = root ? fs::u8path(root) / "bin" / "sh" : fs::path{};
    const auto path = !termux.empty() && fs::is_regular_file(termux) ? termux.u8string() : "/bin/sh";
#else
    const auto path = "/bin/sh";
#endif
    return foregroundPosix(path, {"-c", comando});
#endif
}
