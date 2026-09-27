#pragma once

#include <string>

// Sistema de update oficial da JLScript.
//
// O jls update distribui uma nova versao COMPLETA: jls.exe + JLShell + JLS_AI +
// recursos oficiais sao atualizados juntos pelo instalador oficial, evitando
// misturar componentes de versoes diferentes.
namespace Updater
{
    struct AtualizacaoInfo
    {
        bool ok = false;              // a verificacao foi concluida
        bool disponivel = false;      // existe versao mais nova
        std::string versaoAtual;      // versao do jls.exe em execucao
        std::string versaoDisponivel; // versao mais recente publicada
        std::string nomeInstalador;   // ex.: JLScript-Setup-win-x64-2.4.0.exe
        std::string urlInstalador;    // URL de download do instalador
        std::string sha256;           // checksum esperado do instalador
        std::string erro;             // preenchido quando a verificacao falha
        std::string observacao;       // informacao extra (ex.: sem release publicada)
    };

    // Consulta o manifesto oficial (installer/release-assets.json do repositorio)
    // e compara com a versao atual.
    AtualizacaoInfo verificar();

    // Baixa o instalador, confere o SHA256 e inicia a instalacao silenciosa.
    // Retorna true quando a instalacao foi iniciada com sucesso.
    bool baixarEInstalar(const AtualizacaoInfo& info);

    // Comparacao semantica simples entre versoes "2.3.0" e "2.4.1".
    // < 0 se a < b, 0 se iguais, > 0 se a > b.
    int compararVersoes(const std::string& a, const std::string& b);
}
