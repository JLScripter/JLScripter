#include "application/cli/repl/prompt_renderer.hpp"
#include "application/cli/repl/line_buffer.hpp"
#include "application/cli/repl/line_renderer.hpp"
#include "application/cli/theme/theme_manager.hpp"
#include <fstream>
#include <algorithm>
#include <string>

namespace jls::repl
{
    std::string safeMetadata(const std::string &text)
    {
        return unicode::sanitize(LineRenderer::plain(text.substr(0, 4096)));
    }

    const ProjectContext &PromptRenderer::context(bool git)
    {
        namespace fs = std::filesystem;
        const auto cwd = fs::current_path();
        const auto now = std::chrono::steady_clock::now();
        if (cached.cwd == cwd && cachedGit == git && now - refreshed < std::chrono::seconds(2))
            return cached;
        cached = {};
        cached.cwd = cwd;
        cached.root = cwd;
        cachedGit = git;
        refreshed = now;
        auto parent = cwd;
        for (int depth = 0; depth < 8; ++depth)
        {
            std::error_code error;
            if (fs::exists(parent / "jls.json", error) || fs::exists(parent / "jls.project", error) || fs::exists(parent / ".git", error))
            {
                cached.root = parent;
                break;
            }
            const auto next = parent.parent_path();
            if (next == parent || next.empty())
                break;
            parent = next;
        }
        cached.project = safeMetadata(cached.root.filename().u8string());
        if (git)
        {
            auto gitdir = cached.root / ".git";
            std::error_code error;
            if (fs::is_regular_file(gitdir, error) && fs::file_size(gitdir, error) < 4096)
            {
                std::ifstream input(gitdir);
                std::string line;
                std::getline(input, line);
                if (line.rfind("gitdir: ", 0) == 0)
                    gitdir = cached.root / fs::u8path(line.substr(8));
            }
            const auto head = gitdir / "HEAD";
            if (fs::is_regular_file(head, error) && fs::file_size(head, error) < 4096)
            {
                std::ifstream input(head);
                std::string line;
                std::getline(input, line);
                if (line.rfind("ref: refs/heads/", 0) == 0)
                    cached.branch = safeMetadata(line.substr(16));
                else if (line.size() >= 7)
                    cached.branch = safeMetadata(line.substr(0, 7));
            }
        }
        return cached;
    }
    std::string PromptRenderer::render(const TerminalSettings &settings, bool ai, bool debug,
                                       std::size_t multiline, bool editor, int columns)
    {
        // Never paint a prompt wider than the window: embedded hosts may report
        // a narrow viewport and a long prompt would wrap above the viewport.
        const bool narrow = columns < 28;
        if (editor || multiline)
            return ThemeManager::isNoColor() ? "...> " : (settings.multilineNumbers ? ThemeManager::aplicar(ColorToken::Muted, std::to_string(multiline + 1)) +
                                                            ThemeManager::aplicar(ColorToken::Border, " | ") +
                                                            ThemeManager::aplicar(ColorToken::Prompt, "› ")
                                                      : ThemeManager::aplicar(ColorToken::Border, "  ⋯ ") +
                                                            ThemeManager::aplicar(ColorToken::Prompt, "› "));
        const std::string mode = ai ? "jls:ai" : debug ? "debug"
                                                       : "jls";
        if (ThemeManager::isNoColor() && settings.promptStyle != "context")
            return mode + "> ";
        if (settings.promptStyle == "minimal" || narrow)
            return ThemeManager::aplicar(ColorToken::Prompt, "❯ ");
        if (settings.promptStyle == "context")
        {
            const auto &project = context(settings.gitContext);
            auto label=(project.project.empty() ? "jls" : project.project) +
                (project.branch.empty() ? "" : " | " + project.branch);
            while(unicode::width(label)>std::max(4,columns-7) && !label.empty())
                label.resize(unicode::previous(label,label.size()));
            return ThemeManager::aplicar(ColorToken::Muted, "[") +
                   ThemeManager::aplicar(ColorToken::Path, label) +
                   ThemeManager::aplicar(ColorToken::Muted, "]") +
                   ThemeManager::aplicar(ai ? ColorToken::AI : ColorToken::Prompt, " ❯ ");
        }
        return ThemeManager::aplicar(ColorToken::Border, "┌─") +
               ThemeManager::aplicar(ColorToken::Secondary, "(") +
               ThemeManager::aplicar(ai ? ColorToken::AI : ColorToken::Success, mode) +
               ThemeManager::aplicar(ColorToken::Secondary, ")") +
               ThemeManager::aplicar(ColorToken::Border, "─") +
               ThemeManager::aplicar(ColorToken::Prompt, "❯ ");
    }
}
