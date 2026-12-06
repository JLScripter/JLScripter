#include "application/cli/repl/line_editor.hpp"
#include <algorithm>

namespace jls::repl
{
    ReplLineEditor::ReplLineEditor(terminal::TerminalOutput &sink, const std::vector<std::string> &entries,
                                   CompletionProvider completion, LineRenderer::Highlighter color, std::shared_ptr<terminal::TerminalInputState> savedInput, terminal::TerminalBackend *backend)
        : output(sink), history(entries), complete(std::move(completion)), highlight(std::move(color)), input(std::move(savedInput)), sessionBackend(backend) {}

    LineReadResult ReplLineEditor::read(const std::string &prompt, const EditorOptions &options)
    {
        using terminal::Key;
        auto ownedBackend = sessionBackend ? std::unique_ptr<terminal::TerminalBackend>{} : terminal::TerminalBackend::create(input);
        auto *backend = sessionBackend ? sessionBackend : ownedBackend.get();
        backend->activateInput();
        const bool interactive = backend->capabilities().interactive;
        LineBuffer buffer;
        buffer.set(options.initialPaste);
        LineRenderer renderer(output.direct(), backend->capabilities().ansi);
        renderer.setRows(backend->rows());
        CompletionDisplay decoration;
        CompletionResult matches;
        std::size_t historyIndex = history.size();
        std::string draft, search, savedSearch;
        bool searching = false, menu = false, pasted = !options.initialPaste.empty(), autoDismissed = false;
        const auto updateGhost = [&]
        {
            decoration.ghost.clear();
            if (!interactive || !options.inlineSuggestions || menu || searching || buffer.cursor() != buffer.text().size() || buffer.text().empty())
                return;
            const auto result = complete ? complete(buffer.text(), buffer.cursor()) : CompletionResult{};
            if (result.candidates.size() == 1 && result.start <= buffer.cursor())
            {
                const auto prefix = buffer.text().substr(result.start, buffer.cursor() - result.start);
                if (result.candidates.front().rfind(prefix, 0) == 0)
                    decoration.ghost = result.candidates.front().substr(prefix.size());
            }
        };
        const auto paint = [&]
        { if (interactive) { renderer.setRows(backend->rows()); renderer.draw(prompt,buffer,backend->columns(),decoration,highlight); } };
        const auto redraw = [&]
        { if (interactive && !backend->hasPendingInput()) { updateGhost(); paint(); } };
        std::unique_lock<std::recursive_mutex> initial(output.mutex());
        if (interactive)
            output.beginInput([&]
                              { renderer.erase(backend->columns()); }, paint);
        struct EndInput
        {
            terminal::TerminalOutput &output;
            ~EndInput() { output.endInput(); }
        } endInput{output};
        redraw();
        // The lock is recursive only for redraw/output callbacks. Never retain it
        // while blocking for input: asynchronous program output must remain live.
        const auto accept = [&]
        {
            if (menu && !matches.candidates.empty())
                buffer.replace(matches.start, matches.end, matches.candidates[decoration.selected]);
            menu = false;
            decoration.choices.clear();
            decoration.ghost.clear();
        };
        const auto reverse = [&]
        {
            for (std::size_t i = historyIndex; i > 0; --i)
                if (history[i - 1].find(search) != std::string::npos)
                {
                    historyIndex = i - 1;
                    buffer.set(history[i - 1]);
                    return;
                }
        };
        for (;;)
        {
            if (options.service && options.service(buffer.text().empty() && !backend->hasPendingInput()))
            {
                if (interactive)
                    renderer.erase();
                return {LineReadResult::Kind::Service, {}};
            }
            // Temporarily release the initialization lock as well as the per-event
            // guard. This is balanced even when read() throws.
            initial.unlock();
            terminal::InputEvent event;
            try
            {
                event = backend->read();
            }
            catch (...)
            {
                initial.lock();
                throw;
            }
            initial.lock();
            if (event.key == Key::Idle) {
                // Offer shell commands after the user pauses; never execute or
                // replace source until the user accepts a candidate.
                if(interactive && options.completionMenu && !menu && !searching && !pasted && !autoDismissed &&
                   !buffer.text().empty() && buffer.text().front()=='.' && buffer.cursor()==buffer.text().size() && complete) {
                    auto offered=complete(buffer.text(),buffer.cursor());
                    const auto prefix=buffer.text().substr(offered.start,buffer.cursor()-offered.start);
                    if(!offered.candidates.empty() && std::find(offered.candidates.begin(),offered.candidates.end(),prefix)==offered.candidates.end()) {
                        matches=std::move(offered);menu=true;decoration.ghost.clear();
                        decoration.choices=matches.labels.empty()?matches.candidates:matches.labels;decoration.selected=0;paint();
                    }
                }
                continue;
            }
            if(event.key==Key::Text || event.key==Key::Backspace || event.key==Key::Delete)autoDismissed=false;
            if (options.followInput && event.key != Key::Resize)
                backend->followInput();
            if (event.key == Key::Cancel)
            {
                if (interactive)
                {
                    renderer.erase();
                    output.direct() << prompt << "^C\r\n"
                                    << std::flush;
                }
                return {LineReadResult::Kind::Cancel, {}};
            }
            if (event.key == Key::Eof)
            {
                if (options.executeOnEof)
                {
                    if (interactive)
                        renderer.finish(prompt, buffer, backend->columns(), highlight);
                    return {LineReadResult::Kind::ExecuteBlock, buffer.text(), pasted};
                }
                if (buffer.text().empty())
                {
                    if (interactive)
                        renderer.finish(prompt, buffer, backend->columns());
                    return {LineReadResult::Kind::Eof, {}};
                }
                buffer.erase();
                redraw();
                continue;
            }
            if (searching)
            {
                if (event.key == Key::Text || event.key == Key::Backspace)
                {
                    if (event.key == Key::Text)
                        search += unicode::sanitize(event.text);
                    else if (!search.empty())
                        search.resize(unicode::previous(search, search.size()));
                    historyIndex = history.size();
                    reverse();
                }
                else if (event.key == Key::Search)
                    reverse();
                else if (event.key == Key::Escape)
                {
                    buffer.set(savedSearch);
                    searching = false;
                    decoration.search.clear();
                }
                else if (event.key == Key::Enter)
                {
                    searching = false;
                    decoration.search.clear();
                }
                decoration.search = searching ? search + "_" : "";
                redraw();
                continue;
            }
            if (menu)
            {
                if (event.key == Key::Up || event.key == Key::BackTab)
                    decoration.selected = (decoration.selected + matches.candidates.size() - 1) % matches.candidates.size();
                else if (event.key == Key::Tab && matches.candidates.size()==1)
                    accept();
                else if (event.key == Key::Down || event.key == Key::Tab)
                    decoration.selected = (decoration.selected + 1) % matches.candidates.size();
                else if (event.key == Key::Enter)
                    accept();
                else if (event.key == Key::Escape)
                {
                    menu = false;
                    autoDismissed = true;
                    decoration.choices.clear();
                }
                else
                {
                    menu = false;
                    decoration.choices.clear();
                }
                if (event.key == Key::Up || event.key == Key::Down || event.key == Key::BackTab || event.key == Key::Tab || event.key == Key::Enter || event.key == Key::Escape)
                {
                    redraw();
                    continue;
                }
            }
            switch (event.key)
            {
            case Key::Enter:
                if (interactive)
                    renderer.finish(prompt, buffer, backend->columns(), highlight);
                return {LineReadResult::Kind::Submit, buffer.text(), pasted};
            case Key::Text:
                buffer.insert(interactive ? unicode::sanitize(event.text, true) : event.text);
                break;
            case Key::Paste:
                pasted = true;
                buffer.insert(unicode::sanitize(event.text, true));
                break;
            case Key::Left:
                buffer.left();
                break;
            case Key::Right:
                if (options.acceptRight && !decoration.ghost.empty())
                    buffer.insert(decoration.ghost);
                else
                    buffer.right();
                break;
            case Key::WordLeft:
                buffer.wordLeft();
                break;
            case Key::WordRight:
                buffer.wordRight();
                break;
            case Key::Home:
                buffer.home();
                break;
            case Key::End:
                buffer.end();
                break;
            case Key::Delete:
                buffer.erase();
                break;
            case Key::Backspace:
                buffer.backspace();
                break;
            case Key::Clear:
                renderer.clear();
                if(options.onClear)options.onClear();
                break;
            case Key::Up:
                if (historyIndex)
                {
                    if (historyIndex == history.size())
                        draft = buffer.text();
                    buffer.set(history[--historyIndex]);
                }
                break;
            case Key::Down:
                if (historyIndex < history.size())
                {
                    ++historyIndex;
                    buffer.set(historyIndex == history.size() ? draft : history[historyIndex]);
                }
                break;
            case Key::Search:
                searching = true;
                savedSearch = buffer.text();
                search.clear();
                historyIndex = history.size();
                reverse();
                decoration.search = "_";
                break;
            case Key::Tab:
            case Key::Complete:
                if (complete)
                {
                    matches = complete(buffer.text(), buffer.cursor());
                    if (matches.candidates.size() == 1)
                        buffer.replace(matches.start, matches.end, matches.candidates.front());
                    else if (!matches.candidates.empty())
                    {
                        auto common = matches.candidates.front();
                        for (const auto &candidate : matches.candidates)
                            while (candidate.rfind(common, 0) != 0)
                                common.pop_back();
                        if (common.size() > buffer.cursor() - matches.start && event.key == Key::Tab)
                            buffer.replace(matches.start, matches.end, common);
                        else if (options.completionMenu)
                        {
                            menu = true;
                            decoration.choices = matches.labels.empty() ? matches.candidates : matches.labels;
                            decoration.selected = 0;
                        }
                    }
                }
                break;
            default:
                break;
            }
            redraw();
        }
    }
}
