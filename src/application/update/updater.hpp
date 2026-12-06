#pragma once

#include <cstdint>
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
        std::uint64_t buildDisponivel = 0;
        std::string nomeInstalador;   // JLScript-<versao>-windows-x64-setup.exe
        std::string urlInstalador;    // URL de download do instalador
        std::string sha256;           // checksum esperado do instalador
        std::uint64_t tamanho = 0;    // tamanho exato esperado em bytes
        std::string erro;             // preenchido quando a verificacao falha
        std::string observacao;       // informacao extra (ex.: sem release publicada)
    };

    // Consulta o manifesto oficial (installer/release-assets.json do repositorio)
    // e compara com a versao atual.
    AtualizacaoInfo verificar();

    // Baixa para staging, confere tamanho, SHA256 e Authenticode, e so entao
    // inicia o instalador visivel. Falha fechada se uma prova estiver ausente.
    // Retorna true quando a instalacao foi iniciada com sucesso.
    bool baixarEInstalar(const AtualizacaoInfo& info);

    // Comparacao SemVer, incluindo prefixo v, metadados e pre-releases.
    // < 0 se a < b, 0 se iguais, > 0 se a > b.
    int compararVersoes(const std::string& a, const std::string& b);
}
