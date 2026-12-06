#include "application/cli/repl/terminal_settings_menu.hpp"
#include "application/cli/config_manager.hpp"
#include "application/cli/console_win32.hpp"
#include "application/cli/console.hpp"
#include <algorithm>
#include <iostream>

namespace jls::repl
{
int terminalSettingsMenu()
{
    const auto keys=TerminalSettingsSchema::keys();
    for(;;) {
        auto config=ConfigManager::carregar();
        std::cout << '\n' << ThemeManager::aplicar(ColorToken::Title,"JLShell | Configuracoes do terminal") << '\n';
        for(std::size_t i=0;i<keys.size();++i)
            std::cout << i+1 << ". " << keys[i].substr(9) << " = " << TerminalSettingsSchema::get(config.terminal,keys[i]) << '\n';
        std::cout << "0. Fechar\nEscolha: " << std::flush;
        std::string selected;
        if(!ConsoleWin32::lerLinha(selected) || selected=="0" || selected=="q" || selected=="sair")return 0;
        if(selected.empty() || selected.size()>2 || !std::all_of(selected.begin(),selected.end(),[](unsigned char c){return c>='0' && c<='9';}))continue;
        const auto index=std::stoul(selected);
        if(index<1 || index>keys.size())continue;
        const auto& key=keys[index-1];
        std::cout << key << " (vazio cancela): " << std::flush;
        std::string value,error;
        if(!ConsoleWin32::lerLinha(value))return 0;
        if(value.empty())continue;
        if(!TerminalSettingsSchema::set(config.terminal,key,value,&error)) {TerminalConsole::erro(error);continue;}
        if(!ConfigManager::salvar(config,{key})) {TerminalConsole::erro("Nao foi possivel salvar a configuracao.");continue;}
        ConfigManager::aplicar(config);
        TerminalConsole::sucesso("Configuracao salva: "+key);
    }
}
}
