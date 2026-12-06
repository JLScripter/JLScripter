#include "application/cli/terminal.hpp"
#include "application/cli/jls_cli.hpp"
#include "application/cli/config_manager.hpp"
#include "application/cli/console.hpp"
#include "application/cli/console_win32.hpp"
#include "application/cli/registry_shell.hpp"
#include "application/cli/system/system_companion.hpp"
#include "runtime/execution/preview_session.hpp"
#include "application/cli/terminal/shell_state.hpp"
#include <chrono>
#include <iostream>
#include <algorithm>

CommandRouter Terminal::commandsRegistry()
{
    CommandRouter router;
    const auto add = [&](const std::string &name, std::vector<std::string> aliases, const std::string &description,
                         std::function<int(const std::vector<std::string> &)> handler, const std::string &usage = "",
                         const std::string &category = "JLShell")
    {
        CliCommand command{name, std::move(aliases), description, std::move(handler), category, usage};
        command.origin = "JLShell";
        router.add(std::move(command));
    };
    add(".help", {"ajuda", "help"}, "Comandos e atalhos do JLShell", [this](const auto &args)
        { ajuda(args.size()>1 ? args[1] : ""); return 0; }, ".help [comando|categoria]", "JLShell");
    add(".version", {"versao"}, "Versao do runtime e JLShell", [this](const auto &)
        { versao(); return 0; });
    add(".info", {"info"}, "Informacoes do runtime ou de um pacote", [this](const auto &args)
        {
        if(args.size()==1)info(); else {auto forwarded=args;forwarded[0]="info";return JlsCli(*this).executar(forwarded);} return 0; }, ".info [pacote]");
    add(".history", {"historico"}, "Historico local, com filtro de segredos", [this](const auto &args)
        { if(args.size()==2 && args[1]=="clear"){persistentHistory.clear();historico.clear();std::cout<<"Historico limpo.\n";}else if(args.size()!=1)throw std::invalid_argument("Uso: .history [clear]");else mostrarHistorico(); return 0; }, ".history [clear]");
    add(".load", {}, "Carrega um arquivo na sessao atual do JLShell", [this](const auto &args)
        {
        if(args.size()!=2)throw std::invalid_argument("Uso: .load \"arquivo.jls\"");
        return executarArquivo(args[1], true); }, ".load <arquivo.jls>");
    add(".debug", {}, "Alterna detalhes de depuracao", [this](const auto &)
        {debug();return 0; });
    add("clear", {"limpar", "cls"}, "Limpa a tela e o scrollback; atalho Ctrl+L", [this](const auto &)
        {limpar();return 0; });
    add(".color", {}, "Forca cores mesmo sem suporte ANSI detectado", [](const auto &args)
        {
        if(args.size()==2 && args[1]=="off") {ThemeManager::setNoColor(true); std::cout << "Cores desativadas.\n"; return 0;}
        ThemeManager::setNoColor(false);
        std::cout << ThemeManager::aplicar(ColorToken::Success, "Cores ativadas.") << ' '
                  << ThemeManager::aplicar(ColorToken::Command, ".help") << ' '
                  << ThemeManager::aplicar(ColorToken::Keyword, "va") << ' '
                  << ThemeManager::aplicar(ColorToken::String, "\"texto\"") << ' '
                  << ThemeManager::aplicar(ColorToken::Number, "123") << "\n";
        return 0; }, ".color [off]");
    add("sair", {".exit", ".quit", ".sair", "exit", "quit"}, "Encerra a sessao e volta ao terminal; Ctrl+D/Ctrl+Z com linha vazia", [](const auto &)
        { return -100; });
    add(".editor", {}, "Bloco multiline; Ctrl+D executa, Ctrl+C cancela", [this](const auto &)
        {
        editorMode=true;std::cout << "Editor: Ctrl+D executa; Ctrl+C cancela.\n";return 0; });
    add(".break", {}, "Cancela o bloco atual", [](const auto &)
        { return 0; });
    add(".reset", {}, "Recria somente o contexto do runtime", [this](const auto &)
        {
        executionEngine.resetSession();std::cout << "Contexto da sessao restaurado.\n";return 0; });
    add(".vars", {}, "Lista nomes e tipos, sem avaliar propriedades", [this](const auto &args)
        {
        if(args.size()>2)throw std::invalid_argument("Uso: .vars [nome]");
        if(args.size()==2)std::cout << executionEngine.sessionValue(args[1]).toString() << '\n';
        else for(const auto& binding:executionEngine.sessionBindings()) {
            std::cout << jls::repl::safeMetadata(binding.name) << " : " << binding.type << '\n';
        }
        return 0; }, ".vars [nome]");
    add(".modules", {}, "Bindings de modulos carregados", [this](const auto &)
        {
        for(const auto& binding:executionEngine.sessionBindings())if(binding.module) {
            std::cout << jls::repl::safeMetadata(binding.name) << '\n';
        }
        return 0; });
    add(".cwd", {"pwd"}, "Diretorio atual real", [](const auto &)
        {std::cout << jls::repl::safeMetadata(std::filesystem::current_path().u8string()) << '\n';return 0; });
    add(".cd", {"cd"}, "Muda o diretorio da sessao", [](const auto &args)
        {
        if(args.size()!=2)throw std::invalid_argument("Uso: .cd \"diretorio\"");
        std::filesystem::current_path(std::filesystem::u8path(args[1]));return 0; }, ".cd <diretorio>");
    add(".config", {}, "Configuracao do terminal", [this](const auto &args)
        {
        auto forwarded=args;forwarded[0]="config";if(forwarded.size()==1)forwarded.push_back("terminal");return JlsCli(*this).executar(forwarded); }, ".config [get <chave>|set <chave> <valor>]");
    add(".theme", {}, "Seleciona tema do terminal", [this](const auto &args)
        {
        if(args.size()!=2)throw std::invalid_argument("Uso: .theme <dark|light|mono|jls|inherit>");
        return JlsCli(*this).executar({"config","set","terminal.theme",args[1]}); }, ".theme <tema>");
    add(".reload", {}, "Executa novamente o ultimo arquivo solicitado", [this](const auto &)
        {
        if(lastLoadedFile.empty())throw std::invalid_argument("Nenhum arquivo carregado nesta sessao.");
        return executarArquivo(lastLoadedFile, lastLoadedKeepsSession); });
    add(".time", {}, "Executa codigo e informa tempo real", [this](const auto &args)
        {
        if(args.size()<2)throw std::invalid_argument("Uso: .time <codigo>");
        std::string code;for(std::size_t i=1;i<args.size();++i){if(i>1)code+=' ';code+=args[i];}
        const auto start=std::chrono::steady_clock::now();const int status=executarLinha(code,"<repl>",true);
        std::cout << std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count() << " ms\n";return status; }, ".time <codigo>");
    add(".status", {}, "Estado local, sem consultas de rede", [this](const auto &) {
        std::cout<<"JLShell: "<<jls::terminal::stateName()<<"\nJLScript: " JLS_VERSION "\nDebug: "<<(debugMode?"on":"off")<<"\nPreview: "<<(RuntimePreview::isOpen()?"aberto":"fechado")<<"\n";
        std::cout<<"JLS AI: "<<(JlaiEngine::estaDisponivel()?"bridge disponivel (inicia sob demanda)":"indisponivel")<<"\n";
        std::cout<<"VS Code: "<<(localBridge.status().connected?"conectado":"sem handshake local")<<"\n";return 0;
    });
    add(".context", {}, "Arquivo, projeto, cwd, variaveis e modulos", [this](const auto &) {
        const auto context=promptRenderer.context();const auto bindings=executionEngine.sessionBindings();
        std::cout<<"Arquivo: "<<jls::repl::safeMetadata(lastLoadedFile.empty()?"<repl>":lastLoadedFile)<<"\nProjeto: "<<jls::repl::safeMetadata(context.project)<<"\nDiretorio: "<<jls::repl::safeMetadata(context.cwd.u8string())<<"\nBindings: "<<bindings.size()<<"\nModulos: "<<std::count_if(bindings.begin(),bindings.end(),[](const auto& item){return item.module;})<<"\nModo: REPL\n";return 0;
    });
    add(".vscode", {}, "Estado do handshake local com o VS Code", [this](const auto &)
        {
        const auto status=localBridge.status();
        std::cout << "VS Code: " << (status.connected?"conectado":"desconectado") << '\n'
                  << "Workspace: " << jls::repl::safeMetadata(status.workspace.u8string()) << '\n';return 0; }, ".vscode", "Integracoes");
    const auto system = [this](std::vector<std::string> args)
    {
        if (!args.empty() && args[0] == ".system")
            args.erase(args.begin());
        else if (!args.empty() && args[0].front() == '.')
            args[0].erase(0, 1);
        const jls::system::RequestContext request{lastInputDirect ? jls::system::Origin::UserTyped : jls::system::Origin::RedirectedInput, true, lastInputDirect, true};
        return jls::system::SystemCompanion::execute(args, request, inputBackend.get());
    };
    add(".system", {}, "Informacoes e operacoes locais explicitas", system, ".system <info|cpu|memory|disk|network|processes|ls|tree|cat|open|which> [caminho]", "Sistema");
    router.describe(".system", "Sistema", ".system <subcomando> [--watch|--full|--json|--filter nome|--sort memory|cpu|--interval ms]", {"help","info","cpu","memory","disk","network","processes","monitor","traffic","uptime","ls","tree","cat","open","which","--watch","--full","--json","--filter","--sort","--interval","--once"});
    add(".monitor", {}, "Painel ao vivo: CPU, RAM, rede e taxa de atualizacao", system, ".monitor [--interval 100..10000] [--once|--json]", "Sistema");
    add(".traffic", {}, "Velocidade real de envio e recebimento das interfaces", system, ".traffic [--watch|--json] [--interval ms]", "Sistema");
    add(".uptime", {}, "Tempo de atividade do Windows", system, ".uptime [--json]", "Sistema");
    router.describe(".monitor", "Sistema", ".monitor [--interval 100..10000] [--once|--json]", {"--interval","--once","--json","--full"});
    router.describe(".traffic", "Sistema", ".traffic [--watch|--json] [--interval ms]", {"--watch","--json","--interval"});
    router.describe(".uptime", "Sistema", ".uptime [--json]", {"--json"});
    for (const auto *name : {"ls", "dir", "tree", "cat", "open", "which", "where"})
        add(std::string(".") + name, {name}, "Operacao local: " + std::string(name), system, std::string(".") + name + " [caminho]", "Sistema");
    add(".ai", {}, "Consulta JLS_AI ou alterna o modo de conversa", [this](const auto &args)
        {
        std::string line="jlai";for(std::size_t i=1;i<args.size();++i)line+=" "+args[i];comando(line);return 0; }, ".ai [pergunta]", "Integracoes");
    add(".registry", {"jlsr", "jls-registry"}, "Registry oficial nesta sessao", [](const auto &args)
        { return RegistryShell::executar(std::vector<std::string>(args.begin() + 1, args.end())); }, ".registry [comando]", "Integracoes");
    add(".preview", {}, "Controla o preview do runtime nesta sessao", [this](const auto& args) {
        const auto action=args.size()>1?args[1]:"status";
        if(args.size()==2 && std::filesystem::u8path(action).extension()==".jls")return JlsCli(*this).executar({"preview",action});
        if(args.size()>2)throw std::invalid_argument("Uso: .preview [open|close|reload|reset|status]");
        if(action=="status") { std::cout << "Preview: " << (RuntimePreview::isOpen()?"aberto":"fechado") << '\n';return 0; }
        if(action=="close") { RuntimePreview::send(RuntimePreview::Action::Close);return 0; }
        if(action=="reset") { RuntimePreview::reset();std::cout << "Preview restaurado.\n";return 0; }
        if(action=="reload" && RuntimePreview::send(RuntimePreview::Action::Reload))return 0;
        if(action=="open" && RuntimePreview::isOpen())return 0;
        if(action=="open" || action=="reload") {
            if(lastLoadedFile.empty())throw std::invalid_argument("Nenhum arquivo carregado. Use .run arquivo.jls.");
            return executarArquivo(lastLoadedFile, lastLoadedKeepsSession);
        }
        throw std::invalid_argument("Uso: .preview [open|close|reload|reset|status]");
    }, ".preview [open|close|reload|reset|status]", "Preview");
    router.describe(".preview","Preview",".preview [open|close|reload|reset|status]",{"open","close","reload","reset","status"});
    for (const auto &cli : JlsCli(*this).commandMetadata())
    {
        const auto name = "." + cli.name;
        if (!cli.interactiveAllowed || router.contains(name))
            continue;
        std::vector<std::string> aliases;
        for (const auto &alias : cli.aliases)
            if (!router.contains("." + alias)) aliases.push_back("." + alias);
        if (cli.name == "install" || cli.name == "uninstall" || cli.name == "update" || cli.name == "list" || cli.name == "search" || cli.name == "packages")
            aliases.push_back(cli.name);
        if (cli.category == "Developer" || cli.category == "Pacotes" || cli.name == "dist" || cli.name == "disc") {
            if (!router.contains(cli.name) && std::find(aliases.begin(),aliases.end(),cli.name)==aliases.end()) aliases.push_back(cli.name);
            for (const auto& alias : cli.aliases) if (!router.contains(alias)) aliases.push_back(alias);
        }
        CliCommand forwardedCommand = cli;
        forwardedCommand.name = name;
        forwardedCommand.aliases = aliases;
        forwardedCommand.usage = "." + cli.usage;
        forwardedCommand.handler = [this, command = cli.name](const auto &args)
            {
            auto forwarded=args;forwarded[0]=command;return JlsCli(*this).executar(forwarded); };
        router.add(std::move(forwardedCommand));
    }
    return router;
}
