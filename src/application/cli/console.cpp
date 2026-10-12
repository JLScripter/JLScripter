#include "application/cli/console.hpp"
#include "jls_version.hpp"

#include <algorithm>
#include <iostream>
#include <sstream>
#include <vector>

void TerminalConsole::inicializar()
{
    ConsoleWin32::inicializar();
    ThemeManager::inicializar();
}

void TerminalConsole::cor(ColorToken token)
{
    std::cout << ThemeManager::cor(token);
}

void TerminalConsole::reset()
{
    std::cout << ThemeManager::cor(ColorToken::Normal);
}

void TerminalConsole::limpar()
{
    ConsoleWin32::limparTela();
}

int TerminalConsole::obterLargura()
{
    return ConsoleWin32::obterLargura();
}

int TerminalConsole::obterAltura()
{
    return ConsoleWin32::obterAltura();
}

void TerminalConsole::centralizar(const std::string& texto, ColorToken corToken)
{
    const int largura = obterLargura();
    const int tamTexto = static_cast<int>(texto.size());

    if (tamTexto >= largura || largura <= 50)
    {
        std::cout << ThemeManager::aplicar(corToken, texto) << "\n";
        return;
    }

    const int espacos = (largura - tamTexto) / 2;
    std::cout << std::string(static_cast<size_t>(espacos), ' ')
              << ThemeManager::aplicar(corToken, texto) << "\n";
}

void TerminalConsole::caixa(const std::string& tituloTexto, const std::string& conteudo,
                           ColorToken corBorda, std::ostream& output)
{
    const bool color = &output != &std::cerr || ConsoleWin32::stderrInterativo();
    const auto apply = [color](ColorToken token, const std::string& text) {
        return color ? ThemeManager::aplicar(token, text) : text;
    };
    const int larguraTotal = std::min(obterLargura() - 2, 70);
    if (larguraTotal <= 30)
    {
        output << apply(ColorToken::Title, "=== " + tituloTexto + " ===") << "\n";
        output << conteudo << "\n";
        return;
    }

    const int margem = std::max(0, (obterLargura() - larguraTotal) / 2);
    const std::string prefixo(static_cast<size_t>(margem), ' ');
    const std::string bordaHorizontal(static_cast<size_t>(larguraTotal - 2), '-');
    output << prefixo << apply(corBorda, "+" + bordaHorizontal + "+") << "\n";

    if (!tituloTexto.empty())
    {
        std::string t = " " + tituloTexto + " ";
        const int espLeft = std::max(0, (larguraTotal - 2 - static_cast<int>(t.size())) / 2);
        const int espRight = std::max(0, larguraTotal - 2 - static_cast<int>(t.size()) - espLeft);
        output << prefixo << apply(corBorda, "|")
                  << std::string(static_cast<size_t>(espLeft), ' ')
                  << apply(ColorToken::Title, t)
                  << std::string(static_cast<size_t>(espRight), ' ')
                  << apply(corBorda, "|") << "\n";
        output << prefixo << apply(corBorda, "+" + bordaHorizontal + "+") << "\n";
    }

    std::stringstream ss(conteudo);
    std::string linhaStr;
    const int larguraConteudo = larguraTotal - 4;
    const auto imprimirLinha = [&](const std::string& linha)
    {
        const int resto = larguraConteudo - static_cast<int>(linha.size());
        output << prefixo << apply(corBorda, "| ")
                  << apply(ColorToken::Normal, linha)
                  << std::string(static_cast<size_t>(std::max(0, resto)), ' ')
                  << apply(corBorda, " |") << "\n";
    };
    while (std::getline(ss, linhaStr))
    {
        if (linhaStr.empty())
        {
            imprimirLinha("");
            continue;
        }
        while (static_cast<int>(linhaStr.size()) > larguraConteudo)
        {
            size_t corte = static_cast<size_t>(larguraConteudo);
            while (corte > 0 && corte < linhaStr.size() &&
                   (static_cast<unsigned char>(linhaStr[corte]) & 0xC0) == 0x80)
                --corte;
            const size_t espaco = linhaStr.rfind(' ', corte);
            if (espaco != std::string::npos && espaco > 0)
                corte = espaco;
            imprimirLinha(linhaStr.substr(0, corte));
            linhaStr.erase(0, corte);
            while (!linhaStr.empty() && linhaStr.front() == ' ')
                linhaStr.erase(linhaStr.begin());
        }
        imprimirLinha(linhaStr);
    }
    output << prefixo << apply(corBorda, "+" + bordaHorizontal + "+") << "\n";
}

void TerminalConsole::titulo(const std::string& texto)
{
    std::cout << "\n";
    centralizar("=== " + texto + " ===", ColorToken::Title);
    std::cout << "\n";
}

void TerminalConsole::linha()
{
    const int largura = std::min(obterLargura(), 70);
    std::cout << ThemeManager::aplicar(ColorToken::Secondary, std::string(static_cast<size_t>(largura), '-')) << "\n";
}

void TerminalConsole::sucesso(const std::string& texto)
{
    std::cout << ThemeManager::aplicar(ColorToken::Success, ThemeManager::simbolo(ColorToken::Success) + " " + texto) << "\n";
}

void TerminalConsole::erro(const std::string& texto)
{
    const std::string message = ThemeManager::simbolo(ColorToken::Error) + " " + texto;
    std::cerr << (ConsoleWin32::stderrInterativo() ? ThemeManager::aplicar(ColorToken::Error, message) : message) << "\n";
}

void TerminalConsole::aviso(const std::string& texto)
{
    std::cout << ThemeManager::aplicar(ColorToken::Warning, ThemeManager::simbolo(ColorToken::Warning) + " " + texto) << "\n";
}

void TerminalConsole::info(const std::string& texto)
{
    std::cout << ThemeManager::aplicar(ColorToken::Info, ThemeManager::simbolo(ColorToken::Info) + " " + texto) << "\n";
}

void TerminalConsole::banner()
{
    centralizar("JLShell v" JLS_VERSION, ColorToken::Title);
    centralizar("Ambiente oficial de terminal da JLScript", ColorToken::Secondary);
}

void TerminalConsole::entrada(const std::string& texto)
{
    std::cout << ThemeManager::aplicar(ColorToken::Prompt, texto);
}

void TerminalConsole::pausar()
{
    std::cout << ThemeManager::aplicar(ColorToken::Secondary, "\nPressione ENTER para continuar...");
    std::cin.get();
}
