#include "platform/external_process.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace
{
constexpr size_t limiteSaidaProcesso = 1024 * 1024;
#ifdef _WIN32
std::wstring paraWide(const std::string& texto)
{
    if (texto.empty()) return {};
    const int tamanho = MultiByteToWideChar(CP_UTF8, 0, texto.c_str(), -1, nullptr, 0);
    if (tamanho <= 0) return std::wstring(texto.begin(), texto.end());
    std::wstring resultado(static_cast<size_t>(tamanho), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, texto.c_str(), -1, resultado.data(), tamanho);
    resultado.pop_back();
    return resultado;
}

std::wstring escaparArgumentoWindows(const std::wstring& argumento)
{
    if (argumento.empty()) return L"\"\"";
    if (argumento.find_first_of(L" \t\n\v\"") == std::wstring::npos) return argumento;

    std::wstring saida = L"\"";
    size_t barras = 0;
    for (wchar_t caractere : argumento)
    {
        if (caractere == L'\\') { ++barras; continue; }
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

std::vector<std::string> dividirPath(const char* valor)
{
    std::vector<std::string> partes;
    if (!valor) return partes;
#ifdef _WIN32
    constexpr char separador = ';';
#else
    constexpr char separador = ':';
#endif
    std::string atual;
    for (char c : std::string(valor))
    {
        if (c == separador)
        {
            if (!atual.empty()) partes.push_back(atual);
            atual.clear();
        }
        else atual.push_back(c);
    }
    if (!atual.empty()) partes.push_back(atual);
    return partes;
}
}

std::string ExternalProcess::localizar(
    const std::vector<std::string>& nomes,
    const std::vector<std::string>& candidatosExtras)
{
    std::error_code ec;
    for (const auto& candidato : candidatosExtras)
    {
        if (!candidato.empty() && fs::is_regular_file(fs::u8path(candidato), ec))
            return fs::absolute(fs::u8path(candidato), ec).string();
        ec.clear();
    }

    for (const auto& pasta : dividirPath(std::getenv("PATH")))
    {
        for (const auto& nome : nomes)
        {
            const fs::path candidato = fs::u8path(pasta) / fs::u8path(nome);
            if (fs::is_regular_file(candidato, ec)) return fs::absolute(candidato, ec).string();
            ec.clear();
        }
    }
    return {};
}

ExternalProcessResult ExternalProcess::executar(
    const std::string& executavel,
    const std::vector<std::string>& argumentos,
    std::uint32_t timeoutMs)
{
    ExternalProcessResult resultado;
    if (executavel.empty())
    {
        resultado.erro = "Executável externo não informado.";
        return resultado;
    }

#ifdef _WIN32
    SECURITY_ATTRIBUTES seguranca{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    HANDLE saidaLeitura = nullptr, saidaEscrita = nullptr;
    HANDLE erroLeitura = nullptr, erroEscrita = nullptr;
    if (!CreatePipe(&saidaLeitura, &saidaEscrita, &seguranca, 0) ||
        !SetHandleInformation(saidaLeitura, HANDLE_FLAG_INHERIT, 0) ||
        !CreatePipe(&erroLeitura, &erroEscrita, &seguranca, 0) ||
        !SetHandleInformation(erroLeitura, HANDLE_FLAG_INHERIT, 0))
    {
        if (saidaLeitura) CloseHandle(saidaLeitura);
        if (saidaEscrita) CloseHandle(saidaEscrita);
        if (erroLeitura) CloseHandle(erroLeitura);
        if (erroEscrita) CloseHandle(erroEscrita);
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

    const std::wstring programaWide = paraWide(executavel);
    std::wstring linha = escaparArgumentoWindows(programaWide);
    for (const auto& argumento : argumentos)
        linha += L" " + escaparArgumentoWindows(paraWide(argumento));
    std::vector<wchar_t> buffer(linha.begin(), linha.end());
    buffer.push_back(L'\0');

    const BOOL criado = CreateProcessW(
        programaWide.c_str(), buffer.data(), nullptr, nullptr, TRUE,
        CREATE_NO_WINDOW, nullptr, nullptr, &inicio, &processo);
    CloseHandle(saidaEscrita);
    CloseHandle(erroEscrita);
    if (!criado)
    {
        CloseHandle(saidaLeitura);
        CloseHandle(erroLeitura);
        resultado.erro = "Não foi possível iniciar o processo externo (Windows " +
            std::to_string(GetLastError()) + ").";
        return resultado;
    }
    resultado.iniciado = true;

    auto ler = [&](HANDLE canal, std::string& destino)
    {
        DWORD disponivel = 0;
        while (PeekNamedPipe(canal, nullptr, 0, nullptr, &disponivel, nullptr) && disponivel > 0)
        {
            char bufferLocal[4096];
            DWORD lidos = 0;
            if (!ReadFile(canal, bufferLocal, sizeof(bufferLocal), &lidos, nullptr) || lidos == 0) break;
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
        if (espera == WAIT_OBJECT_0) break;
        const auto decorrido = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - comeco).count();
        if (timeoutMs > 0 && decorrido >= timeoutMs)
        {
            TerminateProcess(processo.hProcess, 124);
            WaitForSingleObject(processo.hProcess, INFINITE);
            resultado.timedOut = true;
            resultado.erro = "Processo externo excedeu o timeout de " + std::to_string(timeoutMs) + " ms.";
            break;
        }
    }
    ler(saidaLeitura, resultado.stdoutText);
    ler(erroLeitura, resultado.stderrText);
    DWORD codigo = 0;
    if (GetExitCodeProcess(processo.hProcess, &codigo)) resultado.exitCode = static_cast<int>(codigo);
    CloseHandle(saidaLeitura);
    CloseHandle(erroLeitura);
    CloseHandle(processo.hThread);
    CloseHandle(processo.hProcess);
#else
    int saida[2], erro[2];
    if (pipe(saida) != 0 || pipe(erro) != 0)
    {
        resultado.erro = "Falha ao criar canais para o processo externo.";
        return resultado;
    }
    const pid_t pid = fork();
    if (pid == 0)
    {
        dup2(saida[1], STDOUT_FILENO);
        dup2(erro[1], STDERR_FILENO);
        close(saida[0]); close(saida[1]); close(erro[0]); close(erro[1]);
        std::vector<char*> argv;
        argv.push_back(const_cast<char*>(executavel.c_str()));
        for (const auto& argumento : argumentos) argv.push_back(const_cast<char*>(argumento.c_str()));
        argv.push_back(nullptr);
        execv(executavel.c_str(), argv.data());
        _exit(127);
    }
    close(saida[1]); close(erro[1]);
    if (pid < 0)
    {
        close(saida[0]); close(erro[0]);
        resultado.erro = "Falha ao iniciar o processo externo.";
        return resultado;
    }
    resultado.iniciado = true;
    fcntl(saida[0], F_SETFL, O_NONBLOCK);
    fcntl(erro[0], F_SETFL, O_NONBLOCK);
    const auto comeco = std::chrono::steady_clock::now();
    int estado = 0;
    auto ler = [&](int canal, std::string& destino)
    {
        char bufferLocal[4096];
        ssize_t lidos = 0;
        while ((lidos = read(canal, bufferLocal, sizeof(bufferLocal))) > 0)
        {
            const size_t restante = destino.size() < limiteSaidaProcesso
                                        ? limiteSaidaProcesso - destino.size()
                                        : 0;
            destino.append(bufferLocal, std::min<size_t>(restante, static_cast<size_t>(lidos)));
            if (static_cast<size_t>(lidos) > restante)
                resultado.outputTruncated = true;
        }
    };
    while (waitpid(pid, &estado, WNOHANG) == 0)
    {
        ler(saida[0], resultado.stdoutText);
        ler(erro[0], resultado.stderrText);
        const auto decorrido = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - comeco).count();
        if (timeoutMs > 0 && decorrido >= timeoutMs)
        {
            kill(pid, SIGKILL);
            waitpid(pid, &estado, 0);
            resultado.timedOut = true;
            resultado.erro = "Processo externo excedeu o timeout de " + std::to_string(timeoutMs) + " ms.";
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    ler(saida[0], resultado.stdoutText);
    ler(erro[0], resultado.stderrText);
    close(saida[0]); close(erro[0]);
    if (WIFEXITED(estado)) resultado.exitCode = WEXITSTATUS(estado);
#endif
    return resultado;
}
