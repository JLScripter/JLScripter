#include "application/cli/repl/diagnostic_renderer.hpp"
#include "application/cli/repl/prompt_renderer.hpp"
#include "application/cli/repl/line_buffer.hpp"
#include "application/cli/theme/theme_manager.hpp"
#include <algorithm>
#include <iostream>
#include <sstream>

namespace jls::repl
{
    void ReplDiagnosticRenderer::render(const JLErrorDiagnostic &error, const std::string &source)
    {
        std::cerr << '\n'
                  << ThemeManager::aplicar(ColorToken::Error, JLError::identificador(error.code) + " | " + safeMetadata(error.mensagem)) << '\n'
                  << ThemeManager::aplicar(ColorToken::Muted, safeMetadata(error.arquivo))
                  << (error.linha > 0 ? ":" + std::to_string(error.linha) : "")
                  << (error.coluna > 0 ? ":" + std::to_string(error.coluna) : "") << '\n';
        if (error.linha > 0)
        {
            std::istringstream input(source);
            std::string line;
            int number = 0;
            while (std::getline(input, line) && ++number <= error.linha + 1)
            {
                if (number < error.linha - 1)
                    continue;
                if (!line.empty() && line.back() == '\r')
                    line.pop_back();
                const std::string visible = safeMetadata(line.substr(0, 512));
                std::cerr << (number == error.linha ? "> " : "  ") << number << " | " << visible << '\n';
                if (number == error.linha)
                {
                    const auto prefix = line.substr(0, std::min<std::size_t>(512, error.coluna > 0 ? static_cast<std::size_t>(error.coluna - 1) : 0));
                    std::cerr << "    | " << std::string(static_cast<std::size_t>(unicode::width(safeMetadata(prefix))), ' ') << ThemeManager::aplicar(ColorToken::Error, "^") << '\n';
                }
            }
        }
        if (!error.funcao.empty())
            std::cerr << "Em: " << safeMetadata(error.funcao) << "()\n";
        if (!error.explicacao.empty())
            std::cerr << safeMetadata(error.explicacao) << '\n';
        if (!error.sugestao.empty())
            std::cerr << "Sugestao: " << safeMetadata(error.sugestao) << '\n';
        std::cerr << '\n';
    }
}
