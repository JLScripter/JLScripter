#include "application/cli/command_router.hpp"
#include "application/cli/console_win32.hpp"
#include "application/cli/repl/line_editor.hpp"
#include "application/cli/repl/prompt_renderer.hpp"
#include "application/cli/repl_history.hpp"
#include "application/cli/terminal/background_process.hpp"
#include "application/cli/terminal/package_adapters.hpp"
#include "application/cli/theme/theme_manager.hpp"
#include "platform/external_process.hpp"
#include "jls_version.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string_view>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace
{
namespace fs = std::filesystem;
using Words = std::vector<std::string>;
using Clock = std::chrono::steady_clock;
using jls::repl::safeMetadata;

constexpr int leave = -100;

const std::map<std::string, Words> tools{
    {"clang", {"clang"}}, {"cmake", {"cmake"}}, {"c++", {"g++", "clang++", "cl"}},
    {"docker", {"docker"}}, {"gcc", {"gcc"}}, {"git", {"git"}}, {"go", {"go"}},
    {"java", {"java"}}, {"javac", {"javac"}}, {"mingw", {"mingw32-make"}},
    {"msys2", {"pacman"}}, {"ninja", {"ninja"}}, {"node", {"node"}},
    {"npm", {"npm.cmd", "npm"}}, {"php", {"php"}}, {"python", {"python3", "python", "py"}},
    {"rust", {"rustc"}}, {"tsc", {"tsc.cmd", "tsc"}}, {"wasm-ld", {"wasm-ld"}}
};

std::string trim(std::string text)
{
    const auto start = text.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return {};
    return text.substr(start, text.find_last_not_of(" \t\r\n") - start + 1);
}

bool identifier(std::string_view text)
{
    return !text.empty() && text.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == std::string_view::npos;
}

void arity(const Words& args, std::size_t min, std::size_t max, const char* usage)
{
    if (args.size() < min || args.size() > max)
        throw std::invalid_argument(std::string("Uso: ") + usage);
}

std::string envGet(const std::string& name)
{
#ifdef _WIN32
    const auto key = fs::u8path(name).wstring();
    const DWORD size = GetEnvironmentVariableW(key.c_str(), nullptr, 0);
    if (!size) return {};
    std::wstring value(size, L'\0');
    const DWORD read = GetEnvironmentVariableW(key.c_str(), value.data(), size);
    if (!read || read >= size) return {};
    value.resize(read);
    return fs::path(value).u8string();
#else
    const auto* value = std::getenv(name.c_str());
    return value ? value : "";
#endif
}

void envSet(const std::string& name, const std::string* value)
{
    if (!identifier(name)) throw std::invalid_argument("Nome de variavel invalido.");
#ifdef _WIN32
    const auto key = fs::u8path(name).wstring();
    const auto wide = value ? fs::u8path(*value).wstring() : L"";
    if (_wputenv_s(key.c_str(), wide.c_str()) != 0 ||
        !SetEnvironmentVariableW(key.c_str(), value ? wide.c_str() : nullptr))
        throw std::runtime_error("Nao foi possivel alterar o ambiente da sessao.");
#else
    if (value ? setenv(name.c_str(), value->c_str(), 1) : unsetenv(name.c_str()))
        throw std::runtime_error("Nao foi possivel alterar o ambiente da sessao.");
#endif
}

class Shell
{
    fs::path location;
    CommandRouter commands;
    jls::repl::TerminalSettings settings;
    jls::repl::PromptRenderer prompt;
    ReplHistory history;
    std::map<std::string, Words> aliases;
    std::map<std::string, std::unique_ptr<BackgroundProcess>> jobs;
    unsigned nextJob = 1;
    bool runningScript = false;
    int status = 0;
    double lastMs = 0;

    void add(std::string name, Words synonyms, std::string usage, std::string description,
             std::function<int(const Words&)> handler)
    {
        commands.add({std::move(name), std::move(synonyms), std::move(description), std::move(handler),
                      "JLShell", std::move(usage)});
    }

    std::string compiler() const
    {
#ifdef _WIN32
        const auto name = "jls.exe";
#else
        const auto name = "jls";
#endif
        const auto configured = envGet("JLS_EXECUTABLE");
        const auto result = ExternalProcess::localizar({name}, {configured, (location.parent_path() / name).u8string()});
        if (result.empty())
            throw std::runtime_error("Instale JLScript ou defina JLS_EXECUTABLE para usar o runtime.");
        return result;
    }

    int jls(const Words& args) const
    {
        if (::jls::shell::usesExternalPackageManager(args)) return ::jls::shell::packageCommand(args);
        return ExternalProcess::interativo(compiler(), args);
    }

    void setTheme(const std::string& name)
    {
        if (name == "jls") ThemeManager::setTema(ThemeStyle::Jls);
        else if (name == "mono") ThemeManager::setTema(ThemeStyle::Mono);
        else if (name == "dark") ThemeManager::setTema(ThemeStyle::Dark);
        else if (name == "light") ThemeManager::setTema(ThemeStyle::Light);
        else throw std::invalid_argument("Tema invalido. Use jls, dark, light ou mono.");
        settings.theme = name;
    }

    void setAlias(const Words& args)
    {
        arity(args, 3, 32, ".alias <nome> <programa> [argumentos]");
        if (!identifier(args[1]) || commands.contains(args[1]))
            throw std::invalid_argument("Nome de alias invalido ou reservado.");
        if (aliases.size() >= 128 && aliases.find(args[1]) == aliases.end())
            throw std::invalid_argument("Limite de 128 aliases.");
        aliases[args[1]] = Words(args.begin() + 2, args.end());
    }

    std::string executablePath(const std::string& name)
    {
        if (name == "jls") return compiler();
        const auto file = fs::u8path(name);
        const auto path = file.has_parent_path() ? ExternalProcess::localizar({}, {name}) : ExternalProcess::localizar({name});
        if (path.empty()) throw std::runtime_error("Programa ausente: " + safeMetadata(name));
        return path;
    }

    int runAlias(Words args, const Words& alias)
    {
        args.erase(args.begin());
        args.insert(args.begin(), alias.begin(), alias.end());
        return ExternalProcess::interativo(executablePath(args.front()), Words(args.begin() + 1, args.end()));
    }

    int listTools()
    {
        for (const auto& [name, candidates] : tools)
        {
            const auto path = ExternalProcess::localizar(candidates);
            std::cout << ThemeManager::aplicar(path.empty() ? ColorToken::Muted : ColorToken::Success, name)
                      << "\t" << (path.empty() ? "ausente" : safeMetadata(path)) << '\n';
        }
        try { const auto path = compiler(); std::cout << "jls\t" << safeMetadata(path) << '\n'; }
        catch (const std::runtime_error&) { std::cout << "jls\t" << "opcional, ausente\n"; }
        return 0;
    }

    jls::repl::CompletionResult complete(const std::string& line, std::size_t cursor)
    {
        jls::repl::CompletionResult result;
        const auto separator = line.find_last_of(" \t", cursor ? cursor - 1 : 0);
        result.start = separator == std::string::npos ? 0 : separator + 1;
        result.start = std::min(result.start, cursor);
        result.end = cursor;
        const auto prefix = line.substr(result.start, cursor - result.start);
        auto addMatch = [&](const std::string& candidate, const std::string& kind)
        {
            if (result.candidates.size() >= 64 || candidate.rfind(prefix, 0) != 0) return;
            result.candidates.push_back(candidate);
            result.labels.push_back(candidate);
            result.kinds.push_back(kind);
            result.categories.push_back("JLShell");
        };
        if (!result.start)
        {
            for (const auto& command : commands.commands()) addMatch(command.name, "Comando");
            for (const auto& [alias, target] : aliases) addMatch(alias, "Alias");
            if (!prefix.empty())
                for (const auto& [name, candidates] : tools)
                    if (name.rfind(prefix, 0) == 0 && !ExternalProcess::localizar(candidates).empty()) addMatch(name, "Ferramenta");
            return result;
        }
        if (line.rfind("cd ", 0) != 0 && line.rfind("jls ", 0) != 0 &&
            line.rfind(".run ", 0) != 0 && line.rfind(".script ", 0) != 0) return result;
        if (prefix.find_first_of("\"'") != std::string::npos) return result;
        const auto path = fs::u8path(prefix);
        const auto parent = path.parent_path();
        std::error_code error;
        fs::directory_iterator iter(parent.empty() ? fs::path(".") : parent, fs::directory_options::skip_permission_denied, error);
        for (std::size_t scanned = 0; !error && iter != fs::directory_iterator{} && scanned++ < 512; iter.increment(error))
        {
            if (line.rfind("cd ", 0) == 0 && !iter->is_directory(error)) continue;
            const auto candidate = (parent / iter->path().filename()).u8string();
            if (candidate.find_first_of(" \t") == std::string::npos) addMatch(candidate, "Caminho");
        }
        return result;
    }

    void registerCommands()
    {
        add("help", {".help", "ajuda"}, "help [comando]", "Comandos e atalhos", [&](const Words& args)
        {
            if (!commands.writeHelp(std::cout, args.size() > 1 ? args[1] : "", "")) return 2;
            std::cout << "Tab: completar | Ctrl+R: historico | Ctrl+L: limpar | Ctrl+C: cancelar\n";
            std::cout << "Comandos externos usam a sintaxe do shell do sistema. Use jls para o runtime.\n";
            return 0;
        });
        add("exit", {"sair", ".exit", ".quit", "quit"}, "exit", "Encerra a sessao", [](const Words&) { return leave; });
        add("clear", {"cls", "limpar"}, "clear", "Limpa a tela", [](const Words&) { ConsoleWin32::limparTela(); return 0; });
        add("pwd", {".cwd"}, "pwd", "Exibe o diretorio", [](const Words&)
        {
            std::cout << safeMetadata(fs::current_path().u8string()) << '\n'; return 0;
        });
        add("cd", {".cd"}, "cd <diretorio>", "Muda o diretorio da sessao", [](const Words& args)
        {
            arity(args, 2, 2, "cd <diretorio>"); fs::current_path(fs::u8path(args[1])); return 0;
        });
        add(".version", {"version", "versao"}, ".version", "Exibe a versao", [](const Words&)
        {
            std::cout << "JLShell " JLS_VERSION "\n"; return 0;
        });
        add(".status", {}, ".status", "Resultado do ultimo comando", [&](const Words&)
        {
            std::cout << "Codigo: " << status << "\tTempo: " << lastMs << " ms\n"; return 0;
        });
        add(".history", {"historico"}, ".history", "Mostra o historico filtrado", [&](const Words&)
        {
            for (const auto& item : history.entries()) std::cout << safeMetadata(item) << '\n';
            return 0;
        });
        add(".script", {}, ".script <arquivo>", "Executa um script local autorizado", [&](const Words& args)
        {
            arity(args, 2, 2, ".script <arquivo>");
            return script(fs::u8path(args[1]));
        });
        add(".start", {}, ".start <programa> [argumentos]", "Inicia um programa em segundo plano", [&](const Words& args)
        {
            arity(args, 2, 64, ".start <programa> [argumentos]");
            if (jobs.size() >= 8) throw std::runtime_error("Limite de 8 tarefas. Consulte .jobs e recolha o resultado com .wait.");
            auto job = std::make_unique<BackgroundProcess>(executablePath(args[1]), Words(args.begin() + 2, args.end()));
            const auto id = std::to_string(nextJob++);
            jobs.emplace(id, std::move(job));
            std::cout << "Tarefa " << id << '\n';
            return 0;
        });
        add(".jobs", {}, ".jobs", "Lista tarefas e codigos de saida", [&](const Words&)
        {
            for (auto& [id, task] : jobs)
            {
                const auto code = task->status();
                std::cout << id << '\t' << (code ? "terminou: " + std::to_string(*code) : "executando") << '\n';
            }
            return 0;
        });
        for (const std::string action : {".wait", ".stop"})
        {
            add(action, {}, action == ".wait" ? ".wait <tarefa> [ms]" : ".stop <tarefa>", "Aguarda ou cancela uma tarefa", [&, action](const Words& args)
            {
                const bool waiting = action == ".wait";
                arity(args, 2, waiting ? 3 : 2, ".wait <tarefa> [ms] ou .stop <tarefa>");
                const auto task = jobs.find(args[1]);
                if (task == jobs.end()) throw std::invalid_argument("Tarefa desconhecida.");
                if (waiting)
                {
                    const auto value = args.size() == 3 ? args[2] : "30000";
                    if (value.empty() || value.size() > 6 || value.find_first_not_of("0123456789") != std::string::npos ||
                        std::stoul(value) < 1 || std::stoul(value) > 300000)
                        throw std::invalid_argument("O timeout deve ser de 1 a 300000 ms.");
                    const auto deadline = Clock::now() + std::chrono::milliseconds(std::stoul(value));
                    while (!task->second->status())
                    {
                        if (Clock::now() >= deadline)
                        {
                            std::cerr << "Tempo esgotado. A tarefa " << args[1] << " continua em segundo plano.\n";
                            return 124;
                        }
                        std::this_thread::sleep_until(std::min(deadline, Clock::now() + std::chrono::milliseconds(25)));
                    }
                }
                else task->second->stop();
                const int code = task->second->wait();
                jobs.erase(task);
                std::cout << "Tarefa " << args[1] << " terminou: " << code << '\n';
                return waiting ? code : 0;
            });
        }
        add(".theme", {}, ".theme <jls|dark|light|mono>", "Tema da sessao", [&](const Words& args)
        {
            arity(args, 2, 2, ".theme <tema>"); setTheme(args[1]); return 0;
        });
        add(".alias", {}, ".alias [nome programa argumentos]", "Lista ou registra um alias da sessao", [&](const Words& args)
        {
            if (args.size() == 1)
                for (const auto& [name, target] : aliases) std::cout << name << "\t" << safeMetadata(target.front()) << '\n';
            else setAlias(args);
            return 0;
        });
        add(".unalias", {}, ".unalias <nome>", "Remove um alias da sessao", [&](const Words& args)
        {
            arity(args, 2, 2, ".unalias <nome>"); return aliases.erase(args[1]) ? 0 : 1;
        });
        add(".env", {}, ".env <nome> [valor]", "Consulta ou define uma variavel da sessao", [&](const Words& args)
        {
            arity(args, 2, 3, ".env <nome> [valor]");
            if (args.size() == 2)
            {
                if (!identifier(args[1]) || ReplHistory::isSensitive(args[1]))
                    throw std::invalid_argument("Nome invalido ou reservado para credenciais.");
                std::cout << safeMetadata(envGet(args[1])) << '\n';
            }
            else envSet(args[1], &args[2]);
            return 0;
        });
        add(".unset", {}, ".unset <nome>", "Remove uma variavel da sessao", [&](const Words& args)
        {
            arity(args, 2, 2, ".unset <nome>"); envSet(args[1], nullptr); return 0;
        });
        add(".which", {"which", "where"}, ".which <programa>", "Localiza executable pelo PATH", [&](const Words& args)
        {
            arity(args, 2, 2, ".which <programa>");
            if (!identifier(args[1]) && fs::u8path(args[1]).has_parent_path())
                throw std::invalid_argument("Informe apenas o nome do programa.");
            auto result = ExternalProcess::localizar({args[1]});
            if (result.empty()) { std::cerr << "Ferramenta ausente: " << safeMetadata(args[1]) << '\n'; return 127; }
            std::cout << safeMetadata(result) << '\n'; return 0;
        });
        add(".tools", {".doctor", "doctor"}, ".tools", "Verifica ferramentas instaladas", [&](const Words&) { return listTools(); });
        add(".pkg", {}, ".pkg <install|remove|list> [npm:pacote|pip:pacote]", "Adapta os gerenciadores npm e pip", [](const Words& args)
        {
            return jls::shell::packageCommand(Words(args.begin() + 1, args.end()));
        });
        add(".project", {}, ".project", "Detecta a tecnologia do projeto atual", [&](const Words&)
        {
            const std::map<std::string, std::string> markers{{"jls.json", "JLScript"}, {"jls.project", "JLScript"},
                {"package.json", "Node.js"}, {"tsconfig.json", "TypeScript"}, {"pyproject.toml", "Python"},
                {"CMakeLists.txt", "C/C++ (CMake)"}, {"Cargo.toml", "Rust"}, {"go.mod", "Go"},
                {"pom.xml", "Java (Maven)"}, {"composer.json", "PHP"}};
            for (auto search = fs::current_path();; search = search.parent_path())
            {
                bool found = false;
                for (const auto& [file, kind] : markers)
                {
                    std::error_code error;
                    if (!fs::is_regular_file(search / file, error)) continue;
                    std::cout << kind << "\t" << file << "\t" << safeMetadata(search.u8string()) << '\n';
                    found = true;
                }
                if (found) return 0;
                if (search == search.root_path()) break;
            }
            std::cout << "Projeto sem manifesto conhecido.\n";
            return 0;
        });
        add("toolchain", {".toolchain"}, "toolchain <list|detect>", "Detecta toolchains reais", [&](const Words& args)
        {
            arity(args, 2, 2, "toolchain <list|detect>");
            if (args[1] != "list" && args[1] != "detect") throw std::invalid_argument("Use toolchain list ou detect.");
            return listTools();
        });
        add("jls", {}, "jls [comando]", "Executa o runtime JLScript", [&](const Words& args) { return jls(Words(args.begin() + 1, args.end())); });
        add("repl", {".repl"}, "repl", "Abre o REPL JLScript", [&](const Words&) { return jls({"repl"}); });
        add(".ai", {"jlsai", "jlai"}, ".ai [modo|pergunta]", "Abre a JLS AI instalada", [&](Words args)
        {
            args[0] = "ai";
            return jls(args);
        });
        for (const std::string name : {"run", "build", "check", "test", "lint", "fmt", "preview", "dist", "disc",
                                       "list", "search", "info", "install", "uninstall", "update", "audit", "package-info"})
        {
            add("." + name, {}, "." + name + " [argumentos]", "Encaminha ao CLI JLScript", [&, name](Words args)
            {
                args[0] = name; return jls(args);
            });
        }
    }

public:
    explicit Shell(fs::path executable) : location(std::move(executable))
    {
        setTheme("jls");
        registerCommands();
    }

    void profile(const fs::path& path)
    {
        std::error_code error;
        if (!fs::is_regular_file(path, error) || fs::file_size(path, error) > 65536 || error)
            throw std::invalid_argument("Perfil invalido ou maior que 64 KiB.");
        std::ifstream input(path, std::ios::binary);
        if (!input) throw std::runtime_error("Nao foi possivel abrir o perfil.");
        for (std::string line; std::getline(input, line);)
        {
            line = trim(std::move(line));
            if (line.empty() || line.front() == '#') continue;
            const auto args = commandWords(line);
            if (args.front() == "theme") { arity(args, 2, 2, "theme <nome>"); setTheme(args[1]); }
            else if (args.front() == "alias") setAlias(args);
            else if (args.front() == "history")
            {
                arity(args, 2, 2, "history <on|off>");
                if (args[1] != "on" && args[1] != "off") throw std::invalid_argument("Use history on ou off.");
                settings.history = args[1] == "on";
            }
            else throw std::invalid_argument("Perfil aceita theme, alias e history.");
        }
    }

    int line(std::string text, bool trusted = true)
    {
        text = trim(std::move(text));
        if (text.empty() || text.front() == '#') return 0;
        if (text.size() > 16000 || text.find_first_of("\r\n") != std::string::npos ||
            text.find('\0') != std::string::npos)
            throw std::invalid_argument("Comando invalido ou maior que 16000 bytes.");
        if (!trusted) throw std::invalid_argument("Texto colado em varias linhas exige revisao e envio de uma linha.");
        const auto boundary = text.find_first_of(" \t");
        const auto first = text.substr(0, boundary);
        if (commands.contains(first)) return commands.dispatch(first, commandWords(text));
        if (auto alias = aliases.find(first); alias != aliases.end()) return runAlias(commandWords(text), alias->second);
        if (text.front() == '!') text = trim(text.substr(1));
        return ExternalProcess::interativoShell(text);
    }

    int script(const fs::path& path)
    {
        if (runningScript) throw std::invalid_argument("Scripts aninhados nao sao suportados.");
        std::error_code error;
        if (!fs::is_regular_file(path, error) || fs::file_size(path, error) > 1024 * 1024 || error)
            throw std::invalid_argument("Script deve ser um arquivo regular de ate 1 MiB.");
        std::ifstream input(path, std::ios::binary);
        if (!input) throw std::runtime_error("Nao foi possivel abrir o script.");
        runningScript = true;
        struct Restore { bool& running; ~Restore() { running = false; } } restore{runningScript};
        unsigned number = 0;
        for (std::string text; std::getline(input, text);)
        {
            ++number;
            try
            {
                const int code = line(text);
                if (code == leave) return 0;
                if (code != 0)
                {
                    std::cerr << "Linha " << number << " terminou com codigo " << code << ".\n";
                    return code;
                }
            }
            catch (const std::exception& error)
            {
                std::cerr << "Linha " << number << ": " << error.what() << '\n'; return 2;
            }
        }
        return 0;
    }

    int interactive()
    {
        auto backend = jls::terminal::TerminalBackend::create();
        if (!backend->capabilities().interactive)
            throw std::runtime_error("Entrada redirecionada. Use -c ou --script explicitamente.");
        jls::terminal::TerminalOutput output;
        history.configure(settings.history, settings.historyLimit);
        history.load();
        jls::repl::ReplLineEditor editor(output, history.entries(),
            [&](const auto& text, auto cursor) { return complete(text, cursor); }, {}, {}, backend.get());
        jls::repl::EditorOptions opts;
        opts.onClear = [] { ConsoleWin32::limparTela(); };
        std::cout << ThemeManager::aplicar(ColorToken::Title, "JLShell " JLS_VERSION)
                  << " | help para comandos\n";
        for (;;)
        {
            const auto& context = prompt.context(settings.gitContext);
            auto title = context.cwd.filename().u8string();
            if (title.empty()) title = context.cwd.u8string();
            if (!context.branch.empty()) title += " [" + context.branch + "]";
            const auto result = editor.read(ThemeManager::aplicar(ColorToken::Prompt, "jlshell " + safeMetadata(title) + " > "), opts);
            if (result.kind == jls::repl::LineReadResult::Kind::Eof) return 0;
            if (result.kind != jls::repl::LineReadResult::Kind::Submit || trim(result.text).empty()) continue;
            const auto entered = trim(result.text);
            if (!result.pasted && entered.find_first_of("\r\n") == std::string::npos &&
                entered.rfind(".env", 0) != 0 && entered.rfind(".alias", 0) != 0)
                history.add(entered);
            const auto start = Clock::now();
            try
            {
                status = line(result.text, !result.pasted || result.text.find_first_of("\r\n") == std::string::npos);
                if (status == leave) return 0;
            }
            catch (const std::exception& error)
            {
                status = 2;
                std::cerr << ThemeManager::aplicar(ColorToken::Error, "JLShell: ") << safeMetadata(error.what()) << '\n';
            }
            lastMs = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        }
    }
};
}

int main(int argc, char* argv[])
{
    ConsoleWin32::inicializar();
    std::atexit(ConsoleWin32::restaurar);
    ThemeManager::inicializar();
    try
    {
        auto args = ConsoleWin32::argumentosUtf8(argc, argv);
        Shell shell(fs::u8path(ConsoleWin32::caminhoExecutavelUtf8(argv[0])));
        if (args.size() >= 2 && args[0] == "--profile")
        {
            shell.profile(fs::u8path(args[1]));
            args.erase(args.begin(), args.begin() + 2);
        }
        if (args.empty()) return shell.interactive();
        if (args == Words{"--help"} || args == Words{"-h"})
        {
            std::cout << "jlshell [--profile arquivo] [-c \"comando\" | --script arquivo | repl]\n";
            return shell.line("help");
        }
        if (args == Words{"--version"} || args == Words{"-v"}) return shell.line(".version");
        if (args == Words{"repl"}) return shell.line("repl");
        if (args.size() == 2 && args[0] == "--script") return shell.script(fs::u8path(args[1]));
        if (args.size() == 2 && args[0] == "-c")
        {
            const int code = shell.line(args[1]); return code == leave ? 0 : code;
        }
        throw std::invalid_argument("Use jlshell --help para consultar os argumentos.");
    }
    catch (const std::exception& error)
    {
        std::cerr << "JLShell: " << safeMetadata(error.what()) << '\n';
        return 2;
    }
}

