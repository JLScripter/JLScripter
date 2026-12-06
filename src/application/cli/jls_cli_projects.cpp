#include "application/cli/jls_cli.hpp"
#include "application/cli/jls_cli_support.hpp"
#include "application/cli/console.hpp"
#include "application/cli/theme/theme_manager.hpp"
#include "application/ai/jlai_locator.hpp"
#include "tooling/package/manifest.hpp"
#include "compiler/bytecode_compiler.hpp"
#include "tooling/build/project_manifest.hpp"
#include "jls_version.hpp"

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;

using jls::cli::detail::minusculo;
using jls::cli::detail::escrever;

namespace
{
    void atualizarConhecimentoJlai()
    {
        const fs::path script = JlaiLocator::encontrarScript();
        if (script.empty())
            return;
        std::string pythonExec = JlaiLocator::encontrarPython();
        if (pythonExec.empty())
            pythonExec = "python";
        const std::string comando = pythonExec + " \"" + script.string() + "\" update";
        const int resultado = std::system(comando.c_str());
        if (resultado != 0)
            std::cerr << ThemeManager::aplicar(ColorToken::Warning, "[aviso] A base da JLS_AI nao foi atualizada automaticamente. Use: jls ai update\n");
    }
}

int JlsCli::novo(const std::vector<std::string> &argumentos)
{
    if (argumentos.size() == 2)
        return criarProjeto("projeto", argumentos[1]) ? 0 : 1;
    if (argumentos.size() == 3 && (argumentos[1] == "pacote" || argumentos[1] == "folder" ||
                                  argumentos[1] == "cli" || argumentos[1] == "terminal"))
        return criarProjeto(argumentos[1] == "folder" ? "pacote" : argumentos[1], argumentos[2]) ? 0 : 1;
    if (argumentos.size() == 3 && (argumentos[1] == "app" || argumentos[1] == "aplicativo"))
        return criarProjeto("app", argumentos[2]) ? 0 : 1;

    TerminalConsole::erro("Uso: jls new <nome> | jls create app <nome> | jls new pacote <nome> | jls new cli <nome>");
    return 1;
}

bool JlsCli::criarProjeto(const std::string &tipo, const std::string &nome) const
{
    if (nome.empty() || nome.find_first_of("\\/:*?\"<>|") != std::string::npos)
    {
        TerminalConsole::erro("Nome de projeto invalido.");
        return false;
    }

    fs::path diretorio = fs::current_path() / nome;
    if (fs::exists(diretorio))
    {
        TerminalConsole::erro("A pasta '" + nome + "' ja existe.");
        return false;
    }

    fs::create_directories(diretorio);
    const std::string arquivo = minusculo(nome) + ".jls";
    std::string principal;
    if (tipo == "pacote")
    {
        principal = "// Código principal do pacote " + nome + "\n";
        escrever(diretorio / arquivo, principal);
        escrever(diretorio / "jls.json",
                 "{\n"
                 "  \"nome\": \"" +
                     nome + "\",\n"
                            "  \"versao\": \"" JLS_VERSION "\",\n"
                            "  \"autor\": \"\",\n"
                            "  \"descricao\": \"\",\n"
                            "  \"principal\": \"" +
                     arquivo + "\"\n"
                               "}\n");
    }
    else if (tipo == "app")
    {
        fs::create_directories(diretorio / "assets");
        principal = "import [#ui, #style]\n\n"
                    "va app = ui.janela()\n"
                    "app.nome(\"" +
                    nome + "\")\n"
                           "app.dispositivo(\"desktop\")\n"
                           "app.ui({\n    main(class=\"app\") {\n        h1(\"" +
                    nome + "\")\n        btn { text = \"Começar\" }\n    }\n})\n"
                           "app.style({ width: 100vw, height: 100vh, background(\"#101010\"), color(\"#ffffff\"), padding: 24px })\n"
                           "app.abrir()\n";
        escrever(diretorio / "app.jls", principal);
        JlsProjectManifest manifest;
        manifest.name = nome;
        manifest.entry = "app.jls";
        manifest.device = "desktop";
        manifest.target = "windows";
        manifest.orientation = "landscape";
        ProjectManifest::save(diretorio / "jls.project", manifest);
    }
    else if (tipo == "cli" || tipo == "terminal")
    {
        const bool interactive = tipo == "terminal";
        fs::create_directories(diretorio / "src" / "commands");
        fs::create_directories(diretorio / "tests");
        principal = "import #cli\n\n"
                    "va app = cli.criar({\n"
                    "    nome: \"" + nome + "\",\n"
                    "    versao: \"1.0.0\",\n"
                    "    descricao: \"Terminal criado com JLScript\",\n"
                    "    modo: \"" + std::string(interactive ? "interativo" : "comando") + "\"\n"
                    "})\n\n"
                    "app.comando(\"ola\", func(ctx) {\n"
                    "    ctx.escrever(\"Olá do " + nome + "!\")\n"
                    "    retorne 0\n"
                    "})\n\n"
                    "app.iniciar()\n";
        escrever(diretorio / "src" / "main.jls", principal);
        escrever(diretorio / "tests" / "cli.test.jls",
                 "import #test como teste\nimport #cli\n\n"
                 "teste(\"comando ola retorna sucesso\", func() {\n"
                 "    va app = cli.criar(\"TesteCli\")\n"
                 "    app.comando(\"ola\", func() { mostrar(\"ola\") })\n"
                 "    va resultado = cli.testar(app, { comando: \"ola\" })\n"
                 "    teste.igual(resultado.codigo, 0)\n"
                 "    teste.igual(resultado.saida, \"ola\\n\")\n"
                 "})\n");
        JlsProjectManifest manifest;
        manifest.name = nome;
        manifest.entry = "src/main.jls";
        manifest.target = "windows-x64";
        ProjectManifest::save(diretorio / "jls.project", manifest);
        escrever(diretorio / "README.md",
                 "# " + nome + "\n\n"
                 "CLI criada com JLScript.\n\n"
                 "- `jls run src/main.jls -- ola` executa um comando.\n"
                 "- `jls test` executa os testes do projeto.\n"
                 "- `jls build --target windows-x64 --output dist/" + nome + ".exe` empacota o runtime.\n");
    }
    else
    {
        principal = "mostrar(\"Ola, " + nome + "!\")\n";
        escrever(diretorio / "app.jls", principal);
    }

    if (!fs::exists(diretorio / "README.md"))
        escrever(diretorio / "README.md", "# " + nome + "\n\nProjeto criado com JLShell v" JLS_VERSION "\n");
    escrever(diretorio / "LICENSE", "MIT License\n");
    escrever(diretorio / ".gitignore", "build/\ndist/\n.jls/\n.jls-cache/\n*.exe\n");

    TerminalConsole::sucesso("Projeto criado em " + diretorio.string());
    return true;
}

fs::path JlsCli::localizarPacote(const std::string &nome) const
{
    const fs::path pasta = fs::current_path() / nome;
    const fs::path direto = pasta / (minusculo(nome) + ".jls");
    if (fs::exists(direto))
        return direto;
    const fs::path legada = pasta / (nome + ".jls");
    if (fs::exists(legada))
        return legada;
    const fs::path atual = fs::current_path() / (minusculo(nome) + ".jls");
    if (fs::exists(atual))
        return atual;
    return {};
}

int JlsCli::atualizarPacote(const std::string &nome)
{
    try
    {
        const fs::path fonte = localizarPacote(nome);
        if (fonte.empty())
        {
            TerminalConsole::erro("Pacote nao encontrado: " + nome);
            return 1;
        }
        PackageInfo pacote = PackageManifest::lerFonte(fonte);
        PackageManifest::salvarPacote(fonte.parent_path(), pacote);
        TerminalConsole::sucesso("pacote.json atualizado em " + (fonte.parent_path() / "pacote.json").string());
        atualizarConhecimentoJlai();
        return 0;
    }
    catch (const std::exception &erro)
    {
        TerminalConsole::erro(std::string("Nao foi possivel atualizar o pacote: ") + erro.what());
        return 1;
    }
}

int JlsCli::publicarPacote(const std::string &nome)
{
    const fs::path fonte = localizarPacote(nome);
    if (fonte.empty())
    {
        TerminalConsole::erro("Pacote nao encontrado: " + nome);
        return 1;
    }
    if (atualizarPacote(nome) != 0)
        return 1;
    if (analisar({"lint", fonte.string()}) != 0)
        return 1;
    try
    {
        BytecodeCompiler compilador;
        compilador.compilarArquivo(fonte.string(), (fonte.parent_path() / "build" / (fonte.stem().string() + ".jlb")).string());
    }
    catch (const std::exception &erro)
    {
        TerminalConsole::erro(std::string("Compilacao do pacote falhou: ") + erro.what());
        return 1;
    }

    TerminalConsole::sucesso("Pacote validado e compilado em build/");
    return 0;
}

int JlsCli::iniciarProjeto(const std::vector<std::string> &argumentos)
{
    if (argumentos.size() >= 2 && (argumentos[1] == "cli" || argumentos[1] == "terminal"))
    {
        const std::string nome = argumentos.size() >= 3 ? argumentos[2] : argumentos[1];
        if (argumentos.size() > 3)
        {
            TerminalConsole::erro("Uso: jls init cli [nome] | jls init terminal [nome]");
            return 1;
        }
        return criarProjeto(argumentos[1], nome) ? 0 : 1;
    }
    if (argumentos.size() > 2)
    {
        TerminalConsole::erro("Uso: jls init [nome] | jls init cli [nome] | jls init terminal [nome]");
        return 1;
    }
    const std::string nome = argumentos.size() >= 2 ? argumentos[1] : fs::current_path().filename().string();
    return criarProjeto("projeto", nome) ? 0 : 1;
}
