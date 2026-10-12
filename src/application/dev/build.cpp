#include "application/dev/build.hpp"

#include "application/cli/console.hpp"
#include "application/cli/theme/theme_manager.hpp"
#include "jls_version.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace
{
    //============================================================
    // Localizacao do executavel e da raiz de desenvolvimento
    //============================================================

    fs::path caminhoExecutavel()
    {
#ifdef _WIN32
        wchar_t buffer[MAX_PATH];
        const DWORD tamanho = GetModuleFileNameW(nullptr, buffer, MAX_PATH);
        if (tamanho > 0 && tamanho < MAX_PATH)
            return fs::path(std::wstring(buffer, tamanho));
        return {};
#else
        char buffer[4096];
        const ssize_t tamanho = readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
        if (tamanho > 0)
        {
            buffer[tamanho] = '\0';
            return fs::path(buffer);
        }
        return {};
#endif
    }

    bool pastaDeDesenvolvimento(const fs::path &pasta)
    {
        return fs::exists(pasta / "CMakeLists.txt") && fs::is_directory(pasta / "src");
    }

    fs::path procurarRaiz(fs::path pasta)
    {
        std::error_code ec;
        pasta = fs::absolute(pasta, ec);
        if (ec)
            return {};
        while (!pasta.empty())
        {
            if (pastaDeDesenvolvimento(pasta))
                return pasta;
            if (pasta == pasta.root_path())
                break;
            pasta = pasta.parent_path();
        }
        return {};
    }

    fs::path encontrarRaizDesenvolvimento()
    {
        const fs::path exe = caminhoExecutavel();
        if (!exe.empty())
            if (const fs::path found = procurarRaiz(exe.parent_path()); !found.empty())
                return found;
        return procurarRaiz(fs::current_path());
    }

    fs::path pastaInstalacaoLocal()
    {
#ifdef _WIN32
        const char *local = std::getenv("LOCALAPPDATA");
        if (local && *local)
            return fs::u8path(local) / "Programs" / "JLScript" / "bin";
#endif
        return {};
    }

    //============================================================
    // Execucao de comandos
    //============================================================

    bool executarComando(const std::string &comando)
    {
        const int codigo = std::system(comando.c_str());
        if (codigo != 0)
            TerminalConsole::erro("O comando falhou (codigo " + std::to_string(codigo) + ").");
        return codigo == 0;
    }

    std::string citar(const std::string &texto)
    {
        return "\"" + texto + "\"";
    }

    //============================================================
    // Comparacao de arquivos
    //============================================================

    bool arquivosIguais(const fs::path &a, const fs::path &b)
    {
        std::error_code ec;
        if (!fs::exists(a, ec) || !fs::exists(b, ec))
            return false;
        if (fs::file_size(a, ec) != fs::file_size(b, ec))
            return false;

        std::ifstream fa(a, std::ios::binary);
        std::ifstream fb(b, std::ios::binary);
        if (!fa || !fb)
            return false;
        char ba[8192], bb[8192];
        while (fa)
        {
            fa.read(ba, sizeof(ba));
            fb.read(bb, sizeof(bb));
            const auto la = fa.gcount();
            const auto lb = fb.gcount();
            if (la != lb)
                return false;
            if (la > 0 && std::memcmp(ba, bb, static_cast<size_t>(la)) != 0)
                return false;
        }
        return true;
    }

    bool copiarArquivo(const fs::path &origem, const fs::path &destino)
    {
        std::error_code ec;
        fs::create_directories(destino.parent_path(), ec);
        fs::copy_file(origem, destino, fs::copy_options::overwrite_existing, ec);
        return !ec;
    }

    //============================================================
    // Snapshot para o modo watch
    //============================================================

    using Snapshot = std::map<std::string, fs::file_time_type>;

    void adicionarArvore(const fs::path &pasta, Snapshot &snap)
    {
        std::error_code ec;
        if (!fs::is_directory(pasta, ec))
            return;
        for (auto it = fs::recursive_directory_iterator(pasta, fs::directory_options::skip_permission_denied, ec);
             it != fs::recursive_directory_iterator(); ++it)
        {
            if (ec)
                break;
            const auto &caminho = it->path();
            if (it->is_directory(ec))
            {
                const std::string nome = caminho.filename().string();
                if (nome == "build" || nome == ".git" || nome == ".jls-cache" || nome == "node_modules" || nome == ".release-sync")
                {
                    it.disable_recursion_pending();
                }
                continue;
            }
            snap[caminho.generic_string()] = it->last_write_time(ec);
        }
    }

    Snapshot criarSnapshot(const fs::path &raizProjeto)
    {
        Snapshot snap;
        adicionarArvore(raizProjeto / "src", snap);
        adicionarArvore(raizProjeto / "include", snap);
        snap[std::string("CMakeLists")] = fs::last_write_time(raizProjeto / "CMakeLists.txt");
        snap[std::string("versao")] = fs::last_write_time(raizProjeto / "installer" / "version.json");
        return snap;
    }

    bool snapshotMudou(const Snapshot &anterior, const fs::path &raizProjeto)
    {
        const Snapshot atual = criarSnapshot(raizProjeto);
        if (atual.size() != anterior.size())
            return true;
        for (const auto &[caminho, tempo] : anterior)
        {
            const auto it = atual.find(caminho);
            if (it == atual.end())
                return true;
            if (it->second != tempo)
                return true;
        }
        return false;
    }
}

namespace DevBuild
{
    //============================================================
    // Modo de desenvolvimento
    //============================================================

    bool emModoDesenvolvimento()
    {
        static const bool resultado = !encontrarRaizDesenvolvimento().empty();
        return resultado;
    }

    fs::path raiz()
    {
        static const fs::path resultado = encontrarRaizDesenvolvimento();
        return resultado;
    }

    //============================================================
    // Configuracao e build
    //============================================================

    bool configurar(bool limpo)
    {
        const fs::path raizProjeto = raiz();
        const fs::path pastaBuild = raizProjeto / "build";

        std::error_code ec;

        // Cache apontando para outra pasta (projeto movido): descarta e reconfigure.
        bool cacheInvalida = false;
        const fs::path cache = pastaBuild / "CMakeCache.txt";
        if (fs::exists(cache))
        {
            std::ifstream entrada(cache);
            std::string linha;
            while (std::getline(entrada, linha))
            {
                if (linha.rfind("CMAKE_HOME_DIRECTORY:INTERNAL=", 0) == 0)
                {
                    std::string registrado = linha.substr(std::string("CMAKE_HOME_DIRECTORY:INTERNAL=").size());
                    std::string esperado = raizProjeto.generic_string();
                    std::replace(registrado.begin(), registrado.end(), '\\', '/');
                    std::transform(registrado.begin(), registrado.end(), registrado.begin(),
                                   [](unsigned char c)
                                   { return static_cast<char>(std::tolower(c)); });
                    std::transform(esperado.begin(), esperado.end(), esperado.begin(),
                                   [](unsigned char c)
                                   { return static_cast<char>(std::tolower(c)); });
                    cacheInvalida = (registrado != esperado);
                    break;
                }
            }
        }

        if (limpo || cacheInvalida)
        {
            TerminalConsole::info("Removendo a pasta build/ para um build limpo...");
            fs::remove_all(pastaBuild, ec);
            if (ec)
            {
                TerminalConsole::erro("Nao foi possivel limpar build/: " + ec.message());
                return false;
            }
        }

        TerminalConsole::info("Configurando CMake (fonte unica: src/ + installer/version.json)...");
        const std::string config = "cmake -S " + citar(raizProjeto.generic_string()) +
                                   " -B " + citar((pastaBuild).generic_string()) + " -DCMAKE_BUILD_TYPE=Release";
        if (!executarComando(config))
            return false;
        return true;
    }

    bool construir(bool limpo)
    {
        if (!emModoDesenvolvimento())
        {
            TerminalConsole::erro("jls dev so funciona na pasta de desenvolvimento (com CMakeLists.txt e src/).");
            return false;
        }
        if (!configurar(limpo))
            return false;

        const fs::path raizProjeto = raiz();
        TerminalConsole::info("Compilando jls.exe a partir do estado atual de src/...");
        const std::string build = "cmake --build " + citar((raizProjeto / "build").generic_string()) +
                                  " --config Release --parallel 8";
        if (!executarComando(build))
            return false;

        const fs::path gerado = raizProjeto / "build" / "jls.exe";
        if (!fs::exists(gerado))
        {
            TerminalConsole::erro("build/jls.exe nao foi gerado.");
            return false;
        }
        TerminalConsole::sucesso("build/jls.exe gerado com sucesso.");

        TerminalConsole::info("Validando o runtime antes da sincronizacao...");
        const std::string tests = "ctest --test-dir " + citar((raizProjeto / "build").generic_string()) +
                                  " -C Release --output-on-failure";
        if (!executarComando(tests))
        {
            TerminalConsole::erro("Os testes falharam. O runtime antigo foi preservado e nenhuma copia sera publicada.");
            return false;
        }

        const fs::path testesIa = raizProjeto / "JLS_AI" / "tests";
        if (fs::is_directory(testesIa))
        {
            TerminalConsole::info("Validando a JLS AI com o runtime recem-compilado...");
            const std::string testesJlsAi =
                "cmake -E chdir " + citar(raizProjeto.generic_string()) +
                " cmake -E env " + citar("JLS_EXECUTABLE=" + gerado.generic_string()) +
                " python -m unittest discover -s JLS_AI/tests -p " + citar("test_*.py");
            if (!executarComando(testesJlsAi))
            {
                TerminalConsole::erro("Os testes da JLS AI falharam. O runtime antigo foi preservado e nenhuma copia sera publicada.");
                return false;
            }
        }

        const fs::path extensao = raizProjeto / "vscode-extension";
        if (fs::exists(extensao / "package.json"))
        {
            TerminalConsole::info("Validando a extensao VS Code com o runtime recem-compilado...");
            const std::string testesExtensao =
                "cmake -E chdir " + citar(extensao.generic_string()) +
                " cmake -E env " + citar("JLS_EXECUTABLE=" + gerado.generic_string()) +
#ifdef _WIN32
                " cmd /d /s /c " + citar("npm test");
#else
                " npm test";
#endif
            if (!executarComando(testesExtensao))
            {
                TerminalConsole::erro("Os testes da extensao falharam. O runtime antigo foi preservado e nenhuma copia sera publicada.");
                return false;
            }
        }

        TerminalConsole::sucesso("Runtime, JLS AI e extensao aprovados. Nova versao liberada para sincronizacao.");
        return true;
    }

    //============================================================
    // Sincronizacao (sem tocar no executavel em execucao)
    //============================================================

    bool sincronizarExecutavel()
    {
        const fs::path raizProjeto = raiz();
        const fs::path pastaBuild = raizProjeto / "build";
        const fs::path pastaRuntime = raizProjeto / "bin";
        const fs::path gerado = pastaBuild / "jls.exe";
        const fs::path atual = pastaRuntime / "jls.exe";
        const fs::path pendente = pastaRuntime / "jls.exe.next";
        const fs::path instalacao = pastaInstalacaoLocal() / "jls.exe";

        if (!fs::exists(gerado))
            return false;

        const bool emUso = (atual == caminhoExecutavel());
        bool dependenciaMudou = false;
        std::error_code ec;
        fs::create_directories(pastaRuntime, ec);
        if (ec)
        {
            TerminalConsole::erro("Nao foi possivel preparar bin/: " + ec.message());
            return false;
        }
        for (const auto &entrada : fs::directory_iterator(pastaBuild, ec))
        {
            if (!entrada.is_regular_file() || entrada.path().extension() != ".dll")
                continue;
            const fs::path destino = pastaRuntime / entrada.path().filename();
            if (arquivosIguais(entrada.path(), destino))
                continue;

            fs::path destinoCopia = destino;
            if (emUso)
                destinoCopia += ".next";
            if (!copiarArquivo(entrada.path(), destinoCopia))
            {
                TerminalConsole::erro("Nao foi possivel sincronizar a dependencia " + entrada.path().filename().string() + ".");
                return false;
            }
            dependenciaMudou = true;
        }

        const bool instalacaoDiferente = !pastaInstalacaoLocal().empty() &&
                                         fs::is_directory(pastaInstalacaoLocal()) &&
                                         !arquivosIguais(gerado, instalacao);
        if (arquivosIguais(gerado, atual))
        {
            fs::remove(pendente, ec);
            if (dependenciaMudou)
                TerminalConsole::info("Dependencias nativas do runtime atualizadas.");
            if (instalacaoDiferente)
                TerminalConsole::info("A instalacao local sera sincronizada ao encerrar esta sessao.");
            return dependenciaMudou || instalacaoDiferente;
        }

        if (emUso)
        {
            // O exe esta em execucao: nao toca nele. Grava .next; a troca ocorre
            // no reinicio, quando o processo atual ja tiver saido.
            if (!copiarArquivo(gerado, pendente))
            {
                TerminalConsole::erro("Nao foi possivel preparar jls.exe.next.");
                return false;
            }
            TerminalConsole::info("Novo jls.exe preparado. A sessao sera reiniciada para ativa-lo.");
            return true;
        }

        if (!copiarArquivo(gerado, atual))
        {
            TerminalConsole::erro("Nao foi possivel atualizar bin/jls.exe.");
            return false;
        }
        TerminalConsole::sucesso("bin/jls.exe atualizado no projeto.");
        return true;
    }

    //============================================================
    // Troca do executavel (sem tocar no processo em execucao)
    //============================================================

    namespace
    {
        void agendarTroca(bool relancar, const std::vector<std::string> &argumentos, const std::string &diretorioAtual)
        {
            const fs::path raizProjeto = raiz();
            const fs::path pastaCache = raizProjeto / ".jls-cache" / "dev";
            const fs::path script = pastaCache / "relaunch.ps1";

            std::error_code ec;
            fs::create_directories(pastaCache, ec);

            const std::string conteudo =
                "param(\n"
                "    [int]$ProcessoId,\n"
                "    [string]$Root,\n"
                "    [string]$WorkDir,\n"
                "    [string]$Argumentos,\n"
                "    [switch]$Relancar\n"
                ")\n"
                "$ErrorActionPreference = 'SilentlyContinue'\n"
                "while (Get-Process -Id $ProcessoId -ErrorAction SilentlyContinue) { Start-Sleep -Milliseconds 200 }\n"
                "Start-Sleep -Milliseconds 300\n"
                "$runtimeBin = Join-Path $Root 'bin'\n"
                "$exeAntigo = Join-Path $runtimeBin 'jls.exe'\n"
                "$exeNovo   = Join-Path $runtimeBin 'jls.exe.next'\n"
                "$exeVelho  = Join-Path $runtimeBin 'jls.exe.old'\n"
                "if (Test-Path -LiteralPath $exeNovo) {\n"
                "    if (Test-Path -LiteralPath $exeVelho) { Remove-Item -LiteralPath $exeVelho -Force }\n"
                "    if (Test-Path -LiteralPath $exeAntigo) { Move-Item -LiteralPath $exeAntigo -Destination $exeVelho -Force }\n"
                "    Move-Item -LiteralPath $exeNovo -Destination $exeAntigo -Force\n"
                "}\n"
                "Get-ChildItem -LiteralPath $runtimeBin -Filter '*.dll.next' -File | ForEach-Object {\n"
                "    $destinoDll = Join-Path $runtimeBin ($_.Name.Substring(0, $_.Name.Length - 5))\n"
                "    Move-Item -LiteralPath $_.FullName -Destination $destinoDll -Force\n"
                "}\n"
                "$installBin = Join-Path $env:LOCALAPPDATA 'Programs\\JLScript\\bin'\n"
                "if (Test-Path -LiteralPath $installBin) {\n"
                "    Copy-Item -LiteralPath $exeAntigo -Destination (Join-Path $installBin 'jls.exe') -Force\n"
                "    Get-ChildItem -LiteralPath $runtimeBin -Filter '*.dll' -File | ForEach-Object {\n"
                "        Copy-Item -LiteralPath $_.FullName -Destination (Join-Path $installBin $_.Name) -Force\n"
                "    }\n"
                "}\n"
                "if ($Relancar) {\n"
                "    $argumentosLista = @()\n"
                "    if ($Argumentos.Trim() -ne '') { $argumentosLista = $Argumentos -split ' ' }\n"
                "    Start-Process -FilePath $exeAntigo -ArgumentList $argumentosLista -WorkingDirectory $WorkDir\n"
                "}\n";

            {
                std::ofstream saida(script, std::ios::binary);
                if (saida)
                    saida << conteudo;
            }

            std::string argumentosTexto;
            for (size_t i = 0; i < argumentos.size(); ++i)
                argumentosTexto += (i > 0 ? " " : "") + argumentos[i];

#ifdef _WIN32
            std::string cmdLine =
                "powershell -NoProfile -ExecutionPolicy Bypass -File \"" + script.string() + "\" -ProcessoId " +
                std::to_string(GetCurrentProcessId()) +
                " -Root \"" + raizProjeto.string() + "\"" +
                " -WorkDir \"" + diretorioAtual + "\"" +
                " -Argumentos \"" + argumentosTexto + "\"" +
                (relancar ? " -Relancar" : "");

            wchar_t *cmdWide = new wchar_t[cmdLine.size() + 1];
            MultiByteToWideChar(CP_UTF8, 0, cmdLine.c_str(), -1, cmdWide, static_cast<int>(cmdLine.size()) + 1);

            STARTUPINFOW si{};
            si.cb = sizeof(si);
            PROCESS_INFORMATION pi{};
            // Processo filho normal: herda o console da sessao, entao o relancamento
            // do modo watch continua na mesma janela do terminal.
            if (CreateProcessW(nullptr, cmdWide, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi))
            {
                CloseHandle(pi.hThread);
                CloseHandle(pi.hProcess);
                delete[] cmdWide;
                return;
            }
            delete[] cmdWide;
            TerminalConsole::erro("Nao foi possivel agendar a troca do jls.exe. Execute 'jls dev build' novamente.");
#else
            (void)argumentosTexto;
            (void)relancar;
            TerminalConsole::info("Troca automatica disponivel apenas no Windows.");
#endif
        }
    }

    void trocarExecutavel(const std::string &mensagem)
    {
        agendarTroca(false, {}, fs::current_path().string());
        TerminalConsole::sucesso(mensagem);
        TerminalConsole::info("A sessao atual sera encerrada e o novo jls.exe ativado. Execute 'jls' novamente para usar a nova versao.");
    }

    void trocarExecutavelERelancar(const std::vector<std::string> &argumentos, const std::string &diretorioAtual)
    {
        agendarTroca(true, argumentos, diretorioAtual);
        TerminalConsole::sucesso("Sessao reiniciada com o novo jls.exe.");
    }

    //============================================================
    // Status
    //============================================================

    int status()
    {
        const fs::path raizProjeto = raiz();
        TerminalConsole::caixa("JLScript Dev - " JLS_VERSION " (build " JLS_BUILD ")",
                               "Modo             : " + std::string(emModoDesenvolvimento() ? "DESENVOLVIMENTO" : "instalado") +
                                   "\nRaiz do projeto  : " + (raizProjeto.empty() ? "(nao encontrada)" : raizProjeto.string()) +
                                   "\nExecutavel atual : " + caminhoExecutavel().string() +
                                   "\nFonte            : " + (raizProjeto.empty() ? "-" : (raizProjeto / "src").string()) +
                                   "\nRuntime local    : " + (raizProjeto.empty() ? "-" : (raizProjeto / "bin" / "jls.exe").string()) +
                                   "\nBuild            : " + (raizProjeto.empty() ? "-" : (raizProjeto / "build" / "jls.exe").string()),
                               ColorToken::Primary);

        if (!emModoDesenvolvimento())
        {
            TerminalConsole::info("Esta copia e uma instalacao. Para obter uma nova versao completa use: jls update");
            return 0;
        }

        const fs::path gerado = raizProjeto / "build" / "jls.exe";
        const fs::path atual = raizProjeto / "bin" / "jls.exe";
        if (fs::exists(gerado) && fs::exists(atual))
        {
            const bool iguais = arquivosIguais(gerado, atual);
            TerminalConsole::info(std::string("build/jls.exe e bin/jls.exe: ") + (iguais ? "sincronizados" : "DIFERENTES - rode 'jls dev build'"));
            const fs::path instalado = pastaInstalacaoLocal() / "jls.exe";
            if (!pastaInstalacaoLocal().empty() && fs::exists(instalado))
                TerminalConsole::info(std::string("build/jls.exe e instalacao local: ") +
                                      (arquivosIguais(gerado, instalado) ? "sincronizados" : "DIFERENTES - rode 'jls dev build'"));
        }
        else if (fs::exists(gerado))
        {
            TerminalConsole::info("build/jls.exe pronto, mas bin/ nao foi sincronizado: rode 'jls dev build'");
        }
        else
        {
            TerminalConsole::info("Nenhum build encontrado: rode 'jls dev build'");
        }
        return 0;
    }

    //============================================================
    // Modo watch
    //============================================================

    int assistir(const std::vector<std::string> &argumentos)
    {
        const fs::path raizProjeto = raiz();
        TerminalConsole::info("Modo watch ativo: reconstruindo quando src/, include/ ou a versao mudarem.");

        if (!construir(false))
            TerminalConsole::aviso("Build inicial falhou. Aguardando alteracoes para tentar novamente...");
        else if (sincronizarExecutavel())
            trocarExecutavelERelancar(argumentos, fs::current_path().string());

        Snapshot snap = criarSnapshot(raizProjeto);
        while (true)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(800));
            if (!snapshotMudou(snap, raizProjeto))
                continue;

            TerminalConsole::info("Alteracao detectada em src/. Reconstruindo...");
            snap = criarSnapshot(raizProjeto);
            if (!construir(false))
            {
                TerminalConsole::erro("Build falhou. Corrija o codigo; vou tentar novamente na proxima alteracao.");
                continue;
            }
            if (!sincronizarExecutavel())
                continue;
            TerminalConsole::sucesso("jls.exe atualizado. Reiniciando a sessao...");
            trocarExecutavelERelancar(argumentos, fs::current_path().string());
            return 0;
        }
    }
}
