#pragma once

#include "application/update/updater.hpp"

namespace UpdateNotifier
{
    // Exibe somente avisos previamente armazenados e agenda uma verificacao
    // desacoplada. Nunca bloqueia a execucao normal da CLI.
    void afterCommand();

    // Executado pelo processo filho oculto criado por afterCommand().
    int backgroundCheck();

    // Atualiza o cache depois de uma verificacao explicita.
    void record(const Updater::AtualizacaoInfo& info);
}
