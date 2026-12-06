#include "application/cli/jls_cli.hpp"
#include "application/cli/terminal.hpp"
#include "application/cli/console.hpp"
#include "application/cli/config_manager.hpp"
#include "application/cli/command_router.hpp"
#include "application/cli/developer_engine.hpp"
#include "application/cli/exit_codes.hpp"
#include "application/cli/theme/theme_manager.hpp"
#include "application/update/update_notifier.hpp"
#include "tooling/package/manifest.hpp"
#include "tooling/package/package.hpp"
#include "diagnostics/runtime_error.hpp"
#include "jls_version.hpp"
#include "std/ui/ui_device.hpp"
#include "std/ui/ui_dist_session.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <chrono>
#include <map>
#include "std/json/json_parser.hpp"
#include "std/json/json_format.hpp"

#include "application/cli/wasm_dist.hpp"
#include "application/dev/native_build.hpp"
#include "application/dev/native_release.hpp"
#include "application/dev/universal_build.hpp"
#include "application/cli/external_package_info.hpp"
#include "application/cli/wasm_serve.hpp"

namespace fs = std::filesystem;

JlsCli::JlsCli()
{
    JlsConfig cfg = ConfigManager::carregar();
    ConfigManager::aplicar(cfg);
}

JlsCli::JlsCli(Terminal &terminal) : terminalInstance(&terminal)
{
    JlsConfig cfg = ConfigManager::carregar();
    ConfigManager::aplicar(cfg);
}

JlsCli::~JlsCli() = default;

Terminal &JlsCli::terminal()
{
    if (!terminalInstance)
    {
        ownedTerminal = std::make_unique<Terminal>();
        terminalInstance = ownedTerminal.get();
    }
    return *terminalInstance;
}

int JlsCli::run(int argc, char *argv[])
{
    {
        std::error_code error;
        // argv[0] uses the active CRT code page on Windows. Resolve the
        // executable through the wide Win32 API before constructing a path,
        // otherwise a packaged CLI fails when its install directory has an
        // accent (for example, "espaços").
        const fs::path executable = fs::absolute(
            fs::u8path(ConsoleWin32::caminhoExecutavelUtf8(argv[0])), error);
        fs::path specific=executable; specific+=".app";
        const bool hasSpecific=fs::is_regular_file(specific,error);
        error.clear();
        const fs::path sidecar = hasSpecific?specific:executable.parent_path() / "jls.app";
        if (!error && fs::is_regular_file(sidecar, error))
        {
            std::ifstream input(sidecar);
            std::string line, entry, mode = "release";
            while (std::getline(input, line))
            {
                if (!line.empty() && line.back() == '\r')
                    line.pop_back();
                if (line.rfind("entry=", 0) == 0)
                    entry = line.substr(6);
                else if (line.rfind("mode=", 0) == 0)
                    mode = line.substr(5);
            }
            if (!entry.empty())
            {
                UIDevices::setDevelopmentMode(mode == "debug");
                const auto entryPath=fs::u8path(entry);
                if(entryPath.is_absolute()||entryPath.has_root_name())throw std::runtime_error("BuildPackageError: entry deve ser relativo ao pacote.");
                const auto root=fs::weakly_canonical(executable.parent_path());
                const auto resolved=fs::weakly_canonical(root/entryPath);
                const auto relative=fs::relative(resolved,root);
                if(relative.empty()||*relative.begin()=="..")throw std::runtime_error("BuildPackageError: entry fora do pacote.");
                std::vector<std::string> args{"run",resolved.u8string(),"--"};
                const auto forwarded=ConsoleWin32::argumentosUtf8(argc,argv);
                args.insert(args.end(),forwarded.begin(),forwarded.end());
                return executar(args);
            }
            throw std::runtime_error("BuildPackageError: jls.app não define entry.");
        }
    }
    return executar(ConsoleWin32::argumentosUtf8(argc, argv));
}

CommandRouter JlsCli::criarRoteador()
{
    CommandRouter router;
    router.add({"run", {"executar", "-r"}, "Executa um arquivo JLScript", [this](const auto &args)
                { if(args.size()>=2 && args[1]=="build") return UniversalBuild::execute(args,[this](const auto& a){return criarRoteador().dispatch(a[0],a);},!ThemeManager::isNoColor(),UniversalBuild::engineIdentity()); if(args.size()>=2 && (args[1]=="update"||args[1]=="release")) return NativeRelease::execute(args,!ThemeManager::isNoColor()); return executarProjeto(args); }});
    router.add({"preview", {}, "Abre o JLScript Device Preview", [this](const auto &args)
                { if(args.size()>=2 && args[1]=="--wasm") {
                    if(args.size()==2) return JlsWasm::serve();
                    if(args.size()==4 && args[2]=="--port" && !args[3].empty() && args[3].size()<=5 && args[3].find_first_not_of("0123456789")==std::string::npos) {
                        auto port=std::stoi(args[3]); if(port>=1024 && port<=65535) return JlsWasm::serve(static_cast<unsigned short>(port));
                    }
                    throw std::runtime_error("Uso: jls preview --wasm [--port 8080]");
                } return visualizarProjeto(args); }});
    router.add({"targets", {}, "Lista targets de build", [this](const auto &args)
                { return listarTargets(args); }});
    router.add({"clean", {}, "Remove intermediários de build", [this](const auto &args)
                { return limparBuild(args); }});
    router.add({"build", {"compilar"}, "Compila para executavel nativo", [this](const auto &args)
                { return compilarProjeto(args); }});
    router.add({"disc", {}, "Empacota aplicativo Windows em disc/", [this](const auto &args) {auto a=args;a[0]="disc";return compilarProjeto(a);}});
    router.describe("disc", "Build", "disc [arquivo.jls] [--target windows|windows-x64] [--release|--debug]");
    router.add({"dist", {}, "Gera distribuicao web estatica com CSS e JSON", [this](const auto &args) {
        if(args.size()<2 || args[1]=="--help" || args[1]=="-h") {std::cout<<"jls dist <arquivo.jls> [--mode source] [--pretty|--minify] [--pwa] ou jls dist <arquivo.jls|arquivo.jlb> --target wasm [--pwa] (experimental)\n";return args.size()<2?2:0;}
        if(args.size()==4 && args[2]=="--target" && args[3]=="wasm") return JlsWasm::dist(args[1]);
        if(args.size()==5 && args[2]=="--target" && args[3]=="wasm" && args[4]=="--pwa") return JlsWasm::dist(args[1], true);
        bool sourceMode=false, pretty=true, formatSeen=false, pwa=false;
        for(size_t i=2;i<args.size();++i) {
            if(args[i]=="--pwa" && !pwa) pwa=true;
            else if(args[i]=="--mode" && i+1<args.size() && args[i+1]=="source" && !sourceMode){sourceMode=true;++i;}
            else if((args[i]=="--pretty" || args[i]=="--minify") && !formatSeen){pretty=args[i]=="--pretty";formatSeen=true;}
            else throw std::runtime_error("DIST: opcao invalida ou repetida: "+args[i]);
        }
        const auto started=std::chrono::steady_clock::now();
        const auto output=fs::current_path()/"dist";
        const auto stage=fs::current_path()/".jls-dist-stage";
        if(fs::exists(output)||fs::is_symlink(output))throw std::runtime_error("DIST: preserve ou renomeie dist antes de compilar");
        if(!fs::create_directory(stage))throw std::runtime_error("DIST: staging existente; confira .jls-dist-stage");
        try {
            UIWeb::DistSession session(stage);
            UIWeb::distPretty=pretty;
            if(sourceMode) {
                UIWeb::distSourceRoot=fs::canonical(fs::current_path());
                auto entry=fs::canonical(fs::u8path(args[1]));
                std::ifstream in(entry,std::ios::binary);
                if(!in || fs::file_size(entry)>16*1024*1024) throw std::runtime_error("DIST source: entrada invalida");
                UIWeb::captureSource(entry,std::string(std::istreambuf_iterator<char>(in),{}));
                std::cout<<"Aviso: fontes .jls serao publicas; nao inclua segredos.\n";
            }
            std::cout<<"[1/4] Executando projeto e resolvendo imports\n";
            const auto code=executarProjeto({"run",args[1]});
            if(code!=0){fs::remove_all(stage);return code;}
            if(!UIWeb::distCaptured || !fs::is_regular_file(stage/"index.html"))throw std::runtime_error("DIST: nenhuma interface capturada; use app.open()");
            std::cout<<"[2/4] Validando distribuicao\n";
            for(const auto* file:{"app.json","manifest.json","assets/style.css"})
                if(!fs::is_regular_file(stage/file)) throw std::runtime_error(std::string("DIST: arquivo ausente: ")+file);
            if(sourceMode) {
                for(const auto& item:UIWeb::distSources) {
                    auto dest=stage/"sources"/fs::u8path(item.first);
                    fs::create_directories(dest.parent_path());
                    std::ofstream out(dest,std::ios::binary);out<<item.second;out.close();
                    if(!out)throw std::runtime_error("DIST: falha ao gravar fonte");
                }
                std::cout<<"Fontes JLScript: "<<UIWeb::distSources.size()<<" (nao executadas no navegador)\n";
            }
            if(pwa) JlsWeb::enablePwa(stage, false);
            std::cout<<"[3/4] Medindo arquivos gerados\n";
            std::map<std::string,uintmax_t> sizes;
            uintmax_t total=0;
            for(const auto& item:fs::recursive_directory_iterator(stage)) if(item.is_regular_file()) {
                auto bytes=item.file_size();total+=bytes;
                sizes.emplace(item.path().lexically_relative(stage).generic_u8string(),bytes);
            }
            std::string report="{\"generator\":\"JLScript\",\"format\":\""+std::string(pretty?"pretty":"minify")+"\",\"runtime\":\"static\",\"files\":[";
            bool first=true;
            for(const auto& item:sizes){
                if(!first)report+=",";
                first=false;
                report+="{\"path\":"+jsonStringificar(Value::fromString(item.first))+",\"bytes\":"+std::to_string(item.second)+"}";
                std::cout<<"  "<<item.first<<"  "<<item.second<<" B\n";
            }
            report+="],\"totalBytesExcludingReport\":"+std::to_string(total)+"}";
            std::ofstream reportFile(stage/"build-report.json",std::ios::binary);
            reportFile<<JsonFormat::stringify(jsonParsear(report),pretty,4);reportFile.close();
            if(!reportFile)throw std::runtime_error("DIST: falha ao gravar relatorio");
            total+=fs::file_size(stage/"build-report.json");
            if(fs::exists(output)||fs::is_symlink(output))throw std::runtime_error("DIST: destino criado durante compilacao");
            fs::rename(stage,output);
            std::cout<<"[4/4] DIST: "<<output.u8string()<<"\n"<<total<<" B | "<<std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-started).count()<<" ms\n";return 0;
        } catch(...) {std::error_code ec;fs::remove_all(stage,ec);throw;}
    }});
    router.describe("dist", "Build", "dist <arquivo.jls> [--mode source] [--pretty|--minify] [--pwa] | dist <arquivo.jls|arquivo.jlb> --target wasm [--pwa]");
    router.add({"toolchain", {}, "Diagnostica ferramentas WASM", [](const auto &args) {
        if(args.size()!=2 || args[1]!="list") { std::cout<<"jls toolchain list\n"; return 2; }
        bool ok=true;
        for(const std::string name : {"clang", "wasm-ld"}) {
            auto path=ExternalProcess::localizar({name+".exe",name});
            std::cout<<name<<": "<<(path.empty()?"ausente":path)<<"\n";
            ok=ok&&!path.empty();
        }
        return ok?0:1;
    }});
    router.describe("toolchain", "Developer", "toolchain list");
    router.add({"package-info", {}, "Consulta metadados publicos de npm, PyPI e GitHub", JlsExternalPackages::run});
    router.describe("package-info", "Developer", "package-info <npm:nome|pip:nome|github:owner/repo>");
    router.add({"audit", {}, "Verifica integridade local de dependencias", [](const auto &args) {
        if(args.size()!=1){std::cout<<"jls audit (integridade local, nao consulta CVEs)\n";return 2;}
        const auto issues=PackageManager::verifyProject(fs::current_path());
        for(const auto& issue:issues)std::cerr<<issue<<"\n";
        if(issues.empty())std::cout<<"Integridade local: OK (sem consulta de vulnerabilidades)\n";
        return issues.empty()?0:1;
    }});
    router.describe("audit", "Pacotes", "audit");
    router.add({"compile", {"bytecode"}, "Gera bytecode JLScript", [this](const auto &args)
                { return compilarBytecode(args); }});
    router.add({"verify-bytecode", {}, "Valida bytecode JLScript", [this](const auto &args)
                { return verificarBytecode(args); }});
    router.add({"test", {"testar"}, "Executa testes do projeto", [this](const auto &args)
                { return testar(args); }});
    router.add({"fmt", {"formatar"}, "Formata codigo JLScript", [this](const auto &args)
                { return formatar(args); }});
    router.add({"lint", {"analisar"}, "Analisa codigo JLScript", [this](const auto &args)
                { return analisar(args); }});
    router.add({"check",{"verificar"},"Analise estatica do projeto",[this](const auto &args){return inspectorCmd(args);}});
    router.add({"inspect",{"inspecionar"},"Inspeciona tokens e AST sem executar",[this](const auto &args){return inspectorCmd(args);}});
    router.add({"symbols",{"simbolos"},"Lista declaracoes do codigo",[this](const auto &args){return inspectorCmd(args);}});
    router.add({"libraries",{"bibliotecas"},"Lista bibliotecas importaveis",[this](const auto &args){return inspectorCmd(args);}});
    router.add({"docs",{"documentar"},"Consulta o catalogo de simbolos",[this](const auto &args){return inspectorCmd(args);}});
    router.add({"explain",{"explicar"},"Explica um diagnostico oficial",[this](const auto &args){return explainCmd(args);}});
    router.add({"cli", {}, "Registra e executa CLIs do projeto", [this](const auto &args)
                { return cliEngine(args); }});
    router.add({"self-update", {}, "Atualiza a linguagem JLScript", [this](const auto &args)
                { return atualizarCli(args); }});
    for (const std::string command : {"install", "uninstall", "update", "list", "search", "info", "packages"})
        router.add({command, {std::map<std::string,std::string>{{"install","instalar"},{"uninstall","desinstalar"},{"update","atualizar"},{"list","listar"},{"search","buscar"},{"info","informacoes"},{"packages","pacotes"}}.at(command)}, "Gerencia dependencias e providers", [this, command](const auto &args)
                    {
                        if (command == "update" && (args.size() == 1 ||
                                                    (args.size() > 1 && (args[1] == "check" || args[1] == "--check" || args[1] == "--background" ||
                                                                         args[1] == "--help" || args[1] == "-h" || args[1] == "help"))))
                            return atualizarCli(args);
                        std::vector<std::string> tail(args.begin() + 1, args.end());
                        if (command == "update" && !tail.empty() && tail.front() == "--packages")
                            tail.erase(tail.begin());
                        if (verbose)
                            tail.push_back("--verbose");
                        return PackageManager().run(command, tail);
                    }});
    router.add({"repl", {}, "Abre o terminal interativo", [this](const auto &)
                { terminal().iniciar(); return 0; }});
    router.add({"config", {"configurar"}, "Configura a CLI", [this](const auto &args)
                { return configCmd(args); }});
    router.add({"new", {}, "Cria um projeto", [this](const auto &args)
                { return novo(args); }});
    router.add({"create", {"criar"}, "Cria projeto ou aplicativo", [this](const auto &args)
                { return novo(args); }});
    router.add({"init", {"iniciar"}, "Inicializa um projeto", [this](const auto &args)
                { return iniciarProjeto(args); }});
    router.add({"fix", {"corrigir"}, "Aplica correcoes seguras", [this](const auto &args)
                { return corrigir(args); }});
    router.add({"ai", {"ia"}, "Abre ou consulta a JLS AI", [this](const auto &args)
                { return ia(args); }});
    router.add({"doctor", {"diagnostico"}, "Verifica o ambiente", [this](const auto &args)
                { return doctor(args); }});
    router.add({"dev", {}, "Ferramentas do checkout de desenvolvimento", [this](const auto &args)
                { if((args.size()==2 || (args.size()==3 && args[2]=="--pwa")) && (fs::u8path(args[1]).extension()==".jlb" || fs::u8path(args[1]).extension()==".jls")) { auto result=JlsWasm::dist(args[1],args.size()==3); return result==0?JlsWasm::serve():result; } return devCmd(args); }});
    router.add({"language", {"linguagem"}, "Cria e executa linguagens do #compiler", [this](const auto &args)
                { return languageCmd(args); }});
    router.add({"selfhost", {}, "Ferramentas de self-hosting da JLScript", [this](const auto &args)
                { return selfhostCmd(args); }});
    router.add({"help", {"--help", "-h", "ajuda"}, "Ajuda por comando ou categoria", [this](const auto &args)
                { if(args.size()>1)ajudaComando(args[1]);else ajuda(); return 0; }});
    router.add({"version", {"--version", "-v", "versao"}, "Versao do runtime", [this](const auto &)
                { std::cout << "JLScript " JLS_VERSION "\n";
                  if(verbose)std::cerr << "[verbose] build: " JLS_BUILD " (" JLS_BUILD_TYPE ")\n" << "[verbose] arch: " JLS_ARCH "\n";
                  return 0; }});
    router.describe("run", "Execucao", "run <arquivo.jls|arquivo.jlb> [--time] [-- argumentos] | run build [--disc|--dist|auto|--project PATH] | run update|release [opcoes]", {"--time", "--"}, {"arquivo.jls"}, {"run app.jls", "run build --parallel 2", "run update --runtime", "run release --installer"});
    router.describe("preview", "Preview", "preview [arquivo.jls] [--target <target>] | preview --wasm [--port 8080]", {"--target", "--wasm", "--port"});
    router.describe("build", "Build", "build [arquivo.jls] [--target <target>] [--release|--debug] [-o <arquivo.exe>]",
                    {"--release", "--debug", "--target", "--output", "--verbose", "-o", "-t"}, {"arquivo.jls (opcional)"}, {"build app.jls --release"});
    router.describe("compile", "Build", "compile <arquivo.jls> [-o <arquivo.jlb>]", {"-o", "--output"});
    router.describe("verify-bytecode", "Build", "verify-bytecode <arquivo.jlb>");
    router.describe("targets", "Build", "targets");
    router.describe("clean", "Build", "clean");
    router.describe("test", "Testes", "test");
    router.describe("fmt", "Qualidade", "fmt [--check] <arquivo.jls|diretorio>", {"--check"});
    router.describe("lint", "Qualidade", "lint <arquivo.jls|diretorio>");
    router.describe("check","Qualidade","check <arquivo.jls|diretorio> [--deep] [--format json]",{"--deep","--format","--backend"});
    router.describe("inspect","Qualidade","inspect <arquivo.jls> [--tokens] [--ast]",{"--tokens","--ast","--deep","--format"});
    router.describe("explain","Qualidade","explain <codigo>");
    router.describe("cli", "Projeto", "cli register|list|run|test|inspect", {}, {"subcomando"}, {"cli list", "cli run meu-comando -- arg"});
    router.describe("fix", "Qualidade", "fix <arquivo.jls|diretorio> --dry-run|--apply", {"--dry-run", "--apply", "--format"});
    for(const auto* name : {"new", "create", "config"})
        router.describe(name, "Projeto", std::string(name) + " [argumentos]");
    router.describe("init", "Projeto", "init [nome] | init cli [nome] | init terminal [nome]");
    for(const auto* name : {"install", "uninstall", "update", "list", "search", "info", "packages"})
        router.describe(name, "Pacotes", std::string(name) + " [pacote] [opcoes]");
    router.describe("ai", "JLS AI", "ai [comando|pergunta]");
    router.describe("repl", "JLShell", "repl");
    router.describe("help", "JLShell", "help [comando|categoria]");
    for(const auto* name : {"self-update", "doctor", "version", "dev"})
        router.describe(name, "Sistema", std::string(name) + " [opcoes]");
    for(const auto* name : {"language", "selfhost"})
        router.describe(name, "Linguagem", std::string(name) + " [comando]");
    jls::developer::registerCommands(router);
    return router;
}

std::vector<CliCommand> JlsCli::commandMetadata() const
{
    auto result = const_cast<JlsCli *>(this)->criarRoteador().commands();
    for (auto &command : result)
    {
        command.handler = {};
        command.interactiveAllowed = command.name != "repl";
    }
    return result;
}

int JlsCli::executar(const std::vector<std::string> &argsInput)
{
    std::vector<std::string> argumentos = argsInput;
    while (!argumentos.empty())
    {
        if (argumentos.front() == "--no-color")
        {
            ThemeManager::setNoColor(true);
            argumentos.erase(argumentos.begin());
        }
        else if (argumentos.front() == "--verbose")
        {
            verbose = true;
            argumentos.erase(argumentos.begin());
        }
        else
            break;
    }

    if (argumentos.empty())
    {
        UpdateNotifier::afterCommand();
        terminal().iniciar();
        return 0;
    }

    if(argumentos.size()>=3 && (argumentos[1]=="run"||argumentos[1]=="-r"||argumentos[1]=="executar") && argumentos[2]=="build") {
        auto path=argumentos.front();argumentos.erase(argumentos.begin());argumentos[0]="run";
        argumentos.insert(argumentos.end(),{"--project",path});
    }
    CommandRouter router = criarRoteador();
    if (const auto* found = router.find(argumentos[0])) argumentos[0] = found->name;
    const std::string &comando = argumentos[0];
    if (!router.contains(comando) && argumentos.size() == 2 && argumentos[1] == "update")
        return atualizarPacote(comando);
    if (!router.contains(comando) && argumentos.size() == 2 && argumentos[1] == "publish")
        return publicarPacote(comando);
    if (!router.contains(comando) && argumentos.size() == 2 && argumentos[1] == "--version")
    {
        const fs::path fonte = localizarPacote(comando);
        if (fonte.empty())
        {
            TerminalConsole::erro("Pacote nao encontrado: " + comando);
            return 1;
        }
        try
        {
            const PackageInfo pacote = PackageManifest::lerFonte(fonte);
            std::cout << "Nome: " << pacote.nome << "\n";
            std::cout << "Versao: " << pacote.versao << "\n";
            std::cout << "Autor: " << pacote.autor << "\n";
            std::cout << "Descricao: " << pacote.descricao << "\n";
            return 0;
        }
        catch (const std::exception &erro)
        {
            TerminalConsole::erro(std::string("Nao foi possivel ler a versao do pacote: ") + erro.what());
            return 1;
        }
    }
    if (fs::u8path(comando).extension() == ".jls" || fs::u8path(comando).extension() == ".jlb")
    {
        std::vector<std::string> direct{"run"};
        direct.insert(direct.end(), argumentos.begin(), argumentos.end());
        int result;
        try { result = executarProjeto(direct); }
        catch (const std::exception &error) { TerminalConsole::erro(error.what()); return 1; }
        UpdateNotifier::afterCommand();
        return result;
    }

    if (router.contains(comando))
    {
        try
        {
            const int result = router.dispatch(comando, argumentos);
            const bool packageCommand = comando == "install" || comando == "uninstall" || comando == "update" || comando == "list" || comando == "search" || comando == "info" || comando == "packages";
            // AI/settings are local-only. Do not launch an implicit network updater.
            if (router.find(comando)->category != "Developer" && !packageCommand && comando != "self-update" && comando != "ai" && comando != "config")
                UpdateNotifier::afterCommand();
            return result;
        }
        catch (const JLRuntimeError &error)
        {
            JLError::renderizar(JLError::analisar(error, "<terminal>"), "");
            return cliExit(CliExitCode::Failure);
        }
        catch (const std::exception &error)
        {
            TerminalConsole::erro(error.what());
            return cliExit(CliExitCode::Failure);
        }
    }

    std::string message = "Comando desconhecido: " + comando;
    const std::string suggestion = router.suggestion(comando);
    if (!suggestion.empty())
        message += "\n\nVoce quis dizer:\n  " + suggestion;
    message += "\n\nUse:\n  jls --help";
    TerminalConsole::erro(message);
    return cliExit(CliExitCode::Usage);
}
