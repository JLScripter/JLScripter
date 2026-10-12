#pragma once

#include <filesystem>
#include <string>
#include <vector>

// Motor de desenvolvimento da JLScript.
//
// Fluxo oficial:  src/ -> build/jls.exe -> bin/jls.exe
//
// O jls.exe e sempre gerado pelo CMake a partir do estado atual de src/.
// Este modulo cuida de executar o pipeline, sincronizar o executavel para a
// bin/ do projeto e reiniciar a sessao sem jamais modificar o executavel que
// esta em execucao.
namespace DevBuild
{
    // true quando o executavel roda dentro da pasta de desenvolvimento
    // (a pasta do executavel ou um ancestral contem CMakeLists.txt + src/).
    bool emModoDesenvolvimento();

    // Raiz do projeto de desenvolvimento (pasta com CMakeLists.txt e src/).
    std::filesystem::path raiz();

    // Configura o projeto CMake (cura caches apontando para outra pasta).
    // Se limpo for true, remove a pasta build/ antes de configurar.
    bool configurar(bool limpo);

    // Executa o pipeline completo: configurar + compilar + testar.
    // Retorna true em caso de sucesso.
    bool construir(bool limpo = false);

    // Sincroniza build/jls.exe e suas DLLs para bin/ do projeto e prepara
    // a instalacao local do Windows para receber o mesmo runtime.
    // Nunca sobrescreve binarios em execucao: quando necessario grava arquivos
    // *.next para troca no reinicio.
    // Retorna true se algum binario mudou (ou sera trocado no reinicio).
    bool sincronizarExecutavel();

    // Troca jls.exe.next -> jls.exe e encerra a sessao atual.
    // Um helper destacado aguarda a saida do processo atual e entao realiza a
    // troca (o exe em execucao nunca e alterado por baixo dos panos).
    void trocarExecutavel(const std::string& mensagem);

    // Igual a trocarExecutavel, mas relanca a sessao com os argumentos
    // informados apos a troca (usado pelo modo watch).
    void trocarExecutavelERelancar(const std::vector<std::string>& argumentos, const std::string& diretorioAtual);

    // Exibe o estado do pipeline de desenvolvimento.
    int status();

    // Modo watch: reconstroi e reinicia automaticamente quando arquivos
    // relevantes de src/, include/ ou a versao mudam.
    int assistir(const std::vector<std::string>& argumentos);
}
