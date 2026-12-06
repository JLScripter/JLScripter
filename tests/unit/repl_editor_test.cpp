#include "application/cli/repl/line_buffer.hpp"
#include "application/cli/terminal/terminal_backend.hpp"
#include "application/cli/repl/line_renderer.hpp"
#include "application/cli/repl/terminal_settings.hpp"
#include "application/cli/terminal/terminal_output.hpp"
#include "application/cli/repl/line_editor.hpp"
#include "application/cli/repl/completion_engine.hpp"
#include "application/cli/repl/prompt_renderer.hpp"
#include "application/cli/repl_history.hpp"
#include "application/cli/command_router.hpp"
#include "application/cli/system/permission_broker.hpp"
#include "application/cli/repl/bracket_matcher.hpp"
#include "application/cli/repl/syntax_highlight.hpp"
#include "application/cli/theme/theme_manager.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <iostream>
#include <sstream>
#include <thread>

class FakeBackend final : public jls::terminal::TerminalBackend
{
    jls::terminal::Capabilities caps;
    std::vector<jls::terminal::InputEvent> events;
    std::size_t index = 0;
    const std::thread::id inputThread = std::this_thread::get_id();

public:
    std::function<void()> onSecondRead;
    explicit FakeBackend(std::vector<jls::terminal::InputEvent> input) : events(std::move(input)) {}
    jls::terminal::InputEvent read() override
    {
        if (index == 1 && onSecondRead)
        {
            auto action = std::move(onSecondRead);
            action();
        }
        return index < events.size() ? events[index++] : jls::terminal::InputEvent{jls::terminal::Key::Eof, {}};
    }
    void interactive()
    {
        caps.interactive = true;
        caps.ansi = true;
    }
    bool hasPendingInput() const override
    {
        assert(std::this_thread::get_id() == inputThread);
        return false;
    }
    int columns() const override { return 24; }
    void followInput() override {}
    const jls::terminal::Capabilities &capabilities() const override { return caps; }
};

int main()
{
    using namespace jls::repl;
    using namespace jls::terminal;
    LineBuffer buffer;
    buffer.set("mostrar(\"ola mndo\")");
    for (int i = 0; i < 5; ++i)
        buffer.left();
    buffer.insert("u");
    assert(buffer.text() == "mostrar(\"ola mundo\")");
    buffer.home();
    buffer.erase();
    assert(buffer.text().front() == 'o');
    buffer.end();
    buffer.backspace();
    assert(buffer.text().back() == '"');
    for (const auto &sample : {std::string("á"), std::string("日本語"), std::string("👨‍👩‍👧‍👦"), std::string("🇧🇷"), std::string("a\xCC\x81")})
    {
        buffer.set(sample);
        buffer.backspace();
        if (sample == "日本語")
            assert(buffer.text() == "日本");
        else
            assert(buffer.text().empty());
    }
    assert(unicode::width("日本語") == 6);
    assert(unicode::width("👨‍👩‍👧‍👦") == 2);
    assert(unicode::sanitize("a\033[31mb").find('\033') == std::string::npos);
    VTInputDecoder decoder;
    InputEvent event;
    decoder.feed("\033[1;5D");
    assert(decoder.next(event) && event.key == Key::WordLeft);
    decoder.feed("\033[200~va a = 1\r\n! danger\033[20");
    assert(!decoder.next(event));
    decoder.feed("1~");
    assert(decoder.next(event) && event.key == Key::Paste);
    assert(event.text == "va a = 1\r\n! danger");
    assert(!decoder.next(event));
    decoder.feed("\033");
    assert(!decoder.next(event));
    assert(decoder.next(event, true) && event.key == Key::Escape);
    decoder.setLineFeedPaste(true);
    decoder.feed("\n\r");
    assert(decoder.next(event) && event.key == Key::Paste && event.text == "\n");
    assert(decoder.next(event) && event.key == Key::Enter);
    TerminalSettings settings;
    assert(TerminalSettingsSchema::set(settings, "terminal.historyLimit", "200"));
    assert(settings.historyLimit == 200);
    assert(!TerminalSettingsSchema::set(settings, "terminal.historyLimit", "99999999"));
    assert(!TerminalSettingsSchema::set(settings, "terminal.promptStyle", "context\nnoColor=0"));
    assert(TerminalSettingsSchema::set(settings, "terminal.promptStyle", "context"));
    std::ostringstream screen;
    LineRenderer renderer(screen, true);
    buffer.set("日本語 + 1234567890123456789012345678901234567890");
    buffer.home();
    renderer.draw("\033[31mjls> \033[0m", buffer, 20);
    assert(renderer.state().rows >= 3 && renderer.state().cursorColumn == 5);
    renderer.draw("jls> ", buffer, 40);
    assert(renderer.state().columns == 40);
    assert(LineRenderer::plain("\033]0;title\a\033[31mHello\033[0m") == "Hello");
    assert(screen.str().find("\033[?1049") == std::string::npos);
    renderer.clear();
    assert(screen.str().find("\033[2J\033[3J\033[H") != std::string::npos);
    assert(!renderer.state().visible);
    {
        std::ostringstream bounded;
        LineRenderer largeRenderer(bounded, true);
        LineBuffer large;
        large.set(std::string(200000, 'x'));
        large.left();
        const auto before = large.text();
        const auto cursor = large.cursor();
        largeRenderer.draw("jls> ", large, 80);
        assert(large.text() == before && large.cursor() == cursor && bounded.str().size() < 4096);
        assert(matchingBrackets("f({x: [1]})", 2) == std::vector<std::size_t>({2, 9}));
        assert(matchingBrackets("\"(quoted)\" // []", 3).empty());
        assert(matchingBrackets("\"\"\"inside \"(\" and []\nmore\"\"\"", 12).empty());
        assert(matchingBrackets("`inside []`", 8).empty());
    }
    std::ostringstream captured;
    auto *previous = std::cout.rdbuf(captured.rdbuf());
    {
        jls::terminal::TerminalOutput output;
        int erased = 0, redrawn = 0;
        output.beginInput([&]
                          { ++erased; }, [&]
                          { ++redrawn; });
        std::cout << "ASYNC" << " EVENT\n";
        assert(erased == 1 && redrawn == 1);
        output.endInput();
        std::cout << "RAW_OUTPUT";
    }
    std::cout.rdbuf(previous);
    assert(captured.str() == "ASYNC EVENT\nRAW_OUTPUT");
    {
        std::ostringstream screen;
        auto *original = std::cout.rdbuf(screen.rdbuf());
        {
            TerminalOutput output;
            std::vector<std::string> history;
            FakeBackend backend({{Key::Text, "va partial"}, {Key::Text, " = 42"}, {Key::Enter, {}}});
            backend.interactive();
            backend.onSecondRead = []
            {std::thread producer([] {std::cout << "ASYNC_PRODUCER\n";});producer.join(); };
            ReplLineEditor editor(output, history, {}, {}, {}, &backend);
            assert(editor.read("jls> ").text == "va partial = 42");
        }
        std::cout.rdbuf(original);
        assert(screen.str().find("ASYNC_PRODUCER") != std::string::npos);
    }
    {
        TerminalOutput output;
        std::vector<std::string> history{"va saved = 12"};
        FakeBackend input({{Key::Text, "ola mndo"}, {Key::Left, {}}, {Key::Left, {}}, {Key::Left, {}}, {Key::Text, "u"}, {Key::Enter, {}}});
        ReplLineEditor editor(output, history, {}, {}, {}, &input);
        assert(editor.read("jls> ").text == "ola mundo");
        FakeBackend cancelled({{Key::Text, "unfinished"}, {Key::Cancel, {}}});
        ReplLineEditor cancelEditor(output, history, {}, {}, {}, &cancelled);
        assert(cancelEditor.read("jls> ").kind == LineReadResult::Kind::Cancel);
        FakeBackend search({{Key::Search, {}}, {Key::Text, "saved"}, {Key::Enter, {}}, {Key::Enter, {}}});
        ReplLineEditor searchEditor(output, history, {}, {}, {}, &search);
        assert(searchEditor.read("jls> ").text == history[0]);
        FakeBackend pasted({{Key::Paste, "func a() {\nretorne 1\n}"}, {Key::Eof, {}}});
        ReplLineEditor pasteEditor(output, history, {}, {}, {}, &pasted);
        EditorOptions options;
        options.executeOnEof = true;
        const auto block = pasteEditor.read("...> ", options);
        assert(block.kind == LineReadResult::Kind::ExecuteBlock && block.text.find("retorne 1") != std::string::npos);
    }
    for (const char *secret : {"--password X", "--token abc", "Bearer X", "api_key=123", "senha='123'", "cookie: abc"})
        assert(ReplHistory::isSensitive(secret));
    assert(!ReplHistory::isSensitive("mostrar(42)"));
    assert(ReplHistory::isSensitive("show(1)\033]0;title\a"));
    CommandRouter registry;
    int called = 0;
    registry.add({"build", {"b"}, "Build", [&](const auto &)
                  {++called;return 7; }});
    assert(registry.dispatch("b", {}) == 7 && called == 1);
    assert(registry.suggestion("buid") == "build");
    registry.describe("build", "Build", "build [arquivo]", {"--release", "--debug"}, {"arquivo"}, {"build app.jls"});
    assert(registry.find("b") == registry.find("build"));
    assert(registry.find("build")->category == "Build");
    assert(registry.find("build")->options.size() == 2);
    assert(registry.find("build")->status == "stable");
    std::ostringstream help;
    assert(registry.writeHelp(help, "build"));
    assert(help.str().find("--release") != std::string::npos);
    assert(!registry.writeHelp(help, "missing"));
    bool duplicate = false;
    try
    {
        registry.add({"other", {"b"}, "Duplicate", {}});
    }
    catch (const std::logic_error &)
    {
        duplicate = true;
    }
    assert(duplicate);
    using namespace jls::system;
    const auto workspace = std::filesystem::current_path();
    assert(PermissionBroker::within(workspace / "inside.jls", workspace));
    assert(!PermissionBroker::within(workspace.parent_path() / "outside.jls", workspace));
    assert(!PermissionBroker::within(workspace / ".." / "outside.jls", workspace));
#ifdef _WIN32
    assert(!PermissionBroker::within(workspace / "inside.jls:stream", workspace));
    assert(!PermissionBroker::within(std::filesystem::path(L"\\\\not-a-server\\share\\outside.jls"), workspace));
#endif
    assert(PermissionBroker::authorize({Origin::RemoteRequest, true, true, true}, Capability::ExecuteProcess) == Decision::Deny);
    assert(PermissionBroker::authorize({Origin::AiRequest, true, true, true}, Capability::ExecuteProcess) == Decision::Deny);
    assert(PermissionBroker::authorize({Origin::AiRequest, true, false, true}, Capability::ReadWorkspace) == Decision::Allow);
    assert(PermissionBroker::authorize({Origin::ExtensionRequest, false, true, true}, Capability::ExecuteProcess) == Decision::Deny);
    assert(PermissionBroker::authorize({Origin::ExtensionRequest, true, false, true}, Capability::ExecuteProcess) == Decision::Confirm);
    assert(PermissionBroker::authorize({Origin::UserTyped, true, true, false}, Capability::ExecuteProcess) == Decision::Allow);
    assert(PermissionBroker::authorize({Origin::RedirectedInput, true, true, true}, Capability::ExecuteProcess) == Decision::Deny);
    int introspections = 0;
    CompletionEngine completion([&](const std::string &receiver)
                                {++introspections;return std::vector<std::string>{receiver.empty()?"mostrar":"math.raiz"}; }, {".load", ".reset"});
    assert(completion.complete("mos", 3).candidates == std::vector<std::string>{"mostrar"});
    assert(completion.complete("mostrar(\"mos", 12).candidates.empty() && introspections == 1);
    assert(completion.complete("math.ra", 7).candidates == std::vector<std::string>{"math.raiz"});
    CompletionEngine packageCompletion({}, {}, []
                                       { return std::vector<std::string>{"postgresql", "sqlite"}; });
    assert(packageCompletion.complete(".install post", 13).candidates == std::vector<std::string>{"postgresql"});
    {
        auto entries=registry.commands();
        auto cli=entries.front();cli.name="jls build";cli.aliases.clear();entries.push_back(cli);
        CompletionEngine contextual([](const auto& receiver){return std::vector<std::string>{receiver.empty()?"nome":"texto.tamanho"};},
            {"build","build","jls build","clear"}, {}, entries, {"build","build"},
            [](const auto& name){return name.find('.')==std::string::npos?"Variable":"Method";});
        const auto blank=contextual.complete("",0);
        assert(blank.candidates==std::vector<std::string>{"build"});
        assert(blank.categories.front()=="Build" && blank.kinds.front()=="Command");
        const auto flags=contextual.complete("jls build --r",13);
        assert(flags.candidates==std::vector<std::string>{"--release"});
        assert(flags.kinds.front()=="Option");
        const auto member=contextual.complete("texto.",6);
        assert(member.candidates==std::vector<std::string>{"texto.tamanho"});
        assert(member.kinds.front()=="Method");
        const auto variable=contextual.complete("no",2);
        assert(variable.candidates==std::vector<std::string>{"nome"} && variable.kinds.front()=="Variable");
        assert(contextual.complete("build",5).candidates==std::vector<std::string>{"build"});
    }
    assert(jls::repl::safeMetadata("project\033]0;attack\a\033[31m!") == "project!");
    PromptRenderer prompt;
    settings.promptStyle = "context";
    const auto contextPrompt = LineRenderer::plain(prompt.render(settings, false, false));
    assert(contextPrompt.find("[") != std::string::npos && contextPrompt.find("]") != std::string::npos);
    settings.promptStyle = "default";
    const auto defaultPrompt = LineRenderer::plain(prompt.render(settings, false, false));

    assert(defaultPrompt.find("jls") != std::string::npos);
    {
        ThemeManager::inicializar();
        ThemeManager::setConfiguredNoColor(false);
        ThemeManager::setNoColor(false);
        ThemeManager::setTema(ThemeStyle::Dark);
        const std::vector<std::string> commands{"clear", "sair", ".help"};
        const auto yellow = ThemeManager::cor(ColorToken::Warning);
        const auto red = ThemeManager::cor(ColorToken::Error);
        assert(!yellow.empty() && !red.empty());
        assert(highlightSource("clear", {}, commands) == ThemeManager::aplicar(ColorToken::Warning, "clear"));
        assert(highlightSource("sair", {}, commands).find(yellow) != std::string::npos);
        assert(highlightSource("clearr", {}, commands).find(red) != std::string::npos);
        assert(highlightSource(".clear", {}, commands).find(red) != std::string::npos);
        assert(highlightSource(".help", {}, commands).find(yellow) != std::string::npos);
        assert(highlightSource("mostrar(42)", {"mostrar"}, commands).find(yellow) != std::string::npos);
        assert(highlightSource("soma(1,2)", {}, commands, {"soma"}).find(red) == std::string::npos);
        assert(highlightSource("valor + 1", {}, commands, {"valor"}).find(red) == std::string::npos);
        assert(highlightSource("va nome = 1", {}, commands).find(red) == std::string::npos);
        assert(highlightSource("parametro + 1", {}, {}).find(red) == std::string::npos);
        const std::string code = "mostrar(\"clear e sair\")";
        assert(LineRenderer::plain(highlightSource(code, {"mostrar"}, commands)) == code);
        std::ostringstream functionScreen;
        LineRenderer functionRenderer(functionScreen, true);
        LineBuffer functionInput;
        functionInput.set("func soma(a,b) { retorne a+b }");
        CompletionDisplay functionDecoration;
        functionDecoration.brackets = {9, 13};
        functionRenderer.draw("jls> ", functionInput, 80, functionDecoration, [&](const auto &part, bool inputStart)
                              { return highlightSource(part, {}, inputStart ? commands : std::vector<std::string>{}); });
        assert(functionScreen.str().find(red) == std::string::npos);
    }
    std::cout << "REPL buffer, Unicode, VT decoder and command colors OK\n";
}
