#include "package.hpp"
#include "../cli/theme/theme_manager.hpp"

#include <iostream>

PackageManager::PackageManager()
{
}

void PackageManager::install(const std::string& nome)
{
    bibliotecas.push_back(nome);
    std::cout << ThemeManager::aplicar(ColorToken::Success, "✓ Biblioteca instalada: " + nome) << "\n";
}

void PackageManager::remove(const std::string& nome)
{
    for (auto it = bibliotecas.begin(); it != bibliotecas.end(); ++it)
    {
        if (*it == nome)
        {
            bibliotecas.erase(it);
            std::cout << ThemeManager::aplicar(ColorToken::Warning, "⚠ Biblioteca removida: " + nome) << "\n";
            return;
        }
    }
    std::cout << ThemeManager::aplicar(ColorToken::Error, "✗ Biblioteca nao encontrada: " + nome) << "\n";
}

void PackageManager::search(const std::string& nome)
{
    std::cout << ThemeManager::aplicar(ColorToken::Info, "ℹ Pesquisando biblioteca: " + nome) << "\n";
    std::cout << ThemeManager::aplicar(ColorToken::Secondary, "  Sistema de pesquisa em desenvolvimento.") << "\n";
}

void PackageManager::list()
{
    std::cout << "\n" << ThemeManager::aplicar(ColorToken::Title, "=== Bibliotecas Instaladas ===") << "\n\n";

    if (bibliotecas.empty())
    {
        std::cout << ThemeManager::aplicar(ColorToken::Secondary, "  Nenhuma biblioteca instalada.") << "\n\n";
        return;
    }

    for (const auto& lib : bibliotecas)
    {
        std::cout << "  " << ThemeManager::aplicar(ColorToken::Success, "✓ ")
                  << ThemeManager::aplicar(ColorToken::Command, lib) << "\n";
    }
    std::cout << "\n";
}