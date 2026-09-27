#include "jerror.hpp"
#include "../cli/console.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <regex>
#include <sstream>
#include <vector>

namespace
{
    bool contem(const std::string &texto, const std::string &termo)
    {
        return texto.find(termo) != std::string::npos;
    }

    std::vector<std::string> linhasDo(const std::string &codigo)
    {
        std::vector<std::string> linhas;
        std::stringstream entrada(codigo);
        std::string linha;
        while (std::getline(entrada, linha))
            linhas.push_back(linha);
        return linhas;
    }

    std::string minusculo(std::string texto)
    {
        std::transform(texto.begin(), texto.end(), texto.begin(),
                       [](unsigned char c)
                       { return static_cast<char>(std::tolower(c)); });
        return texto;
    }
}

JLErrorDiagnostic JLError::analisar(const std::string &mensagem, const std::string &arquivo)
{
    JLErrorDiagnostic erro;
    erro.code = JLErrorCode::INTERNAL;
    erro.mensagem = mensagem;
    erro.arquivo = arquivo.empty() ? "<terminal>" : arquivo;
    erro.explicacao = "A execucao foi interrompida antes de concluir o programa.";
    erro.sugestao = "Revise o trecho indicado e tente novamente.";

    std::smatch correspondencia;
    if (std::regex_search(mensagem, correspondencia, std::regex("Linha ([0-9]+)")))
        erro.linha = std::stoi(correspondencia[1].str());

    if (std::regex_search(mensagem, correspondencia, std::regex("Coluna ([0-9]+)")))
        erro.coluna = std::stoi(correspondencia[1].str());

    const std::string normalizada = minusculo(mensagem);
    if (contem(mensagem, "ArgumentError:"))
    {
        erro.code = JLErrorCode::ARGUMENT;
        erro.explicacao = "Os argumentos da chamada não correspondem aos parâmetros declarados pela função.";
        erro.sugestao = "Confira nomes, ordem, duplicidade e parâmetros obrigatórios da chamada.";
    }
    else if (contem(normalizada, "falha ao vincular a porta") ||
        contem(normalizada, "porta http invalida") ||
        contem(normalizada, "address already in use") ||
        contem(normalizada, "address in use"))
    {
        erro.code = JLErrorCode::PORT_UNAVAILABLE;
        erro.explicacao = "A porta solicitada já está sendo usada por outro processo ou não pode ser aberta.";
        erro.sugestao = "Encerre o processo que usa a porta ou escolha outra: criarApi(3001).";
    }
    else if (contem(mensagem, "Variavel nao encontrada"))
    {
        erro.code = JLErrorCode::VARIABLE_NOT_FOUND;
        erro.explicacao = "Uma variável foi usada antes de ser declarada neste escopo.";
        erro.sugestao = "Declare a variável com 'va' ou confira se o nome foi escrito corretamente.";
    }
    else if (contem(mensagem, "Modulo oficial inexistente") || contem(mensagem, "Biblioteca externa"))
    {
        erro.code = JLErrorCode::MODULE_NOT_FOUND;
        erro.explicacao = "A biblioteca solicitada não está disponível para este projeto.";
        erro.sugestao = "Confira o nome da biblioteca. Exemplo: '#http', e não '#htpp'.";
    }
    else if (contem(normalizada, "duração") || contem(normalizada, "duracao") ||
             contem(normalizada, "unidade de tempo") || contem(normalizada, "timer exige"))
    {
        erro.code = JLErrorCode::TYPE;
        erro.explicacao = "O valor informado não representa uma duração válida para a operação de tempo.";
        erro.sugestao = "Use uma quantidade não negativa e uma unidade válida, como 500 ms ou 2 segundos.";
    }
    else if (contem(normalizada, "adb") || contem(normalizada, "android") ||
             contem(normalizada, "bluetooth") || contem(normalizada, "dispositivo") ||
             contem(normalizada, "conexão") || contem(normalizada, "conexao") ||
             contem(normalizada, "connection") ||
             contem(normalizada, "endereço ip") || contem(normalizada, "endereco ip") ||
             contem(normalizada, "porta inválida") || contem(normalizada, "porta invalida"))
    {
        erro.code = JLErrorCode::DEVICE_CONNECTION;
        erro.explicacao = "A conexão com o dispositivo não está disponível, autorizada ou compatível com a operação solicitada.";
        erro.sugestao = "Confira o transporte, o identificador, a autorização do aparelho e a disponibilidade do ADB/Bluetooth.";
    }
    else if (contem(mensagem, "Funcao nao encontrada") || contem(mensagem, "Metodo") || contem(mensagem, "Membro"))
    {
        erro.code = JLErrorCode::FUNCTION_NOT_FOUND;
        erro.explicacao = "A função ou método chamado não existe no contexto atual.";
        erro.sugestao = "Confira a grafia e importe ou declare a função antes de usá-la.";
    }
    else if (contem(mensagem, "Esperado") || contem(mensagem, "Expressao inesperada") || contem(mensagem, "Encontrado:"))
    {
        erro.code = JLErrorCode::SYNTAX;
        erro.explicacao = "A estrutura do código não corresponde à sintaxe esperada pela JLScript.";
        erro.sugestao = "Verifique parênteses, chaves, aspas e separadores próximos ao marcador.";
    }
    else if (contem(mensagem, "Arquivo nao encontrado"))
    {
        erro.code = JLErrorCode::FILE_NOT_FOUND;
        erro.explicacao = "O arquivo informado não existe ou não pode ser aberto.";
        erro.sugestao = "Confira o caminho e o nome do arquivo .jls.";
    }
    return erro;
}

std::string JLError::identificador(JLErrorCode codigo)
{
    switch (codigo)
    {
    case JLErrorCode::VARIABLE_NOT_FOUND:
        return "JL001";
    case JLErrorCode::MODULE_NOT_FOUND:
        return "JL002";
    case JLErrorCode::SYNTAX:
        return "JL003";
    case JLErrorCode::TYPE:
        return "JL004";
    case JLErrorCode::FILE_NOT_FOUND:
        return "JL005";
    case JLErrorCode::API_NOT_FOUND:
        return "JL006";
    case JLErrorCode::HTTP:
        return "JL007";
    case JLErrorCode::PORT_UNAVAILABLE:
        return "JL601";
    case JLErrorCode::DEVICE_CONNECTION:
        return "JL701";
    case JLErrorCode::INVALID_IMPORT:
        return "JL008";
    case JLErrorCode::FUNCTION_NOT_FOUND:
        return "JL009";
    case JLErrorCode::ARGUMENT:
        return "JL013";
    default:
        return "JL010";
    }
}

std::string JLError::titulo(JLErrorCode codigo)
{
    switch (codigo)
    {
    case JLErrorCode::VARIABLE_NOT_FOUND:
        return "Variável não encontrada";
    case JLErrorCode::MODULE_NOT_FOUND:
        return "Biblioteca inexistente";
    case JLErrorCode::SYNTAX:
        return "Erro de sintaxe";
    case JLErrorCode::TYPE:
        return "Duração inválida";
    case JLErrorCode::FUNCTION_NOT_FOUND:
        return "Função inexistente";
    case JLErrorCode::ARGUMENT:
        return "Argumentos inválidos";
    case JLErrorCode::FILE_NOT_FOUND:
        return "Arquivo não encontrado";
    case JLErrorCode::PORT_UNAVAILABLE:
        return "Porta indisponível";
    case JLErrorCode::DEVICE_CONNECTION:
        return "Conexão com dispositivo";
    default:
        return "Erro interno da linguagem";
    }
}

void JLError::salvarUltimoErro(const JLErrorDiagnostic &erro, const std::string &codigo)
{
    namespace fs = std::filesystem;
    const fs::path cache = fs::current_path() / ".jls-cache";
    std::error_code erroSistema;
    fs::create_directories(cache, erroSistema);
    if (erroSistema)
        return;

    std::ofstream arquivo(cache / "last-error.txt", std::ios::binary);
    if (!arquivo)
        return;

    arquivo << "codigo=" << identificador(erro.code) << "\n"
            << "mensagem=" << erro.mensagem << "\n"
            << "explicacao=" << erro.explicacao << "\n"
            << "sugestao=" << erro.sugestao << "\n"
            << "arquivo=" << erro.arquivo << "\n"
            << "linha=" << erro.linha << "\n"
            << "coluna=" << erro.coluna << "\n"
            << "--- fonte ---\n"
            << codigo;
}

void JLError::renderizar(const JLErrorDiagnostic &erro, const std::string &codigo)
{
    if (erro.code == JLErrorCode::DEVICE_CONNECTION)
    {
        std::string motivo = erro.mensagem;
        const std::string prefixo = "Falha na conexão Android/ADB: ";
        if (motivo.rfind(prefixo, 0) == 0)
            motivo.erase(0, prefixo.size());

        std::cout << "\n";
        TerminalConsole::erro("JL701 — Não foi possível conectar ao dispositivo");
        std::cout << "Motivo: " << motivo << "\n";
        std::cout << "Dica: verifique o IP/porta, ative a depuração USB ou sem fio e aceite a autorização no Android.\n\n";
        return;
    }

    std::ostringstream detalhes;
    detalhes << "Arquivo: " << erro.arquivo << "\n";
    if (erro.linha > 0)
        detalhes << "Linha: " << erro.linha << "\n";
    if (erro.coluna > 0)
        detalhes << "Coluna: " << erro.coluna << "\n";
    const auto linhas = linhasDo(codigo);
    if (erro.linha > 0 && erro.linha <= static_cast<int>(linhas.size()))
    {
        const int inicio = std::max(1, erro.linha - 1);
        const int fim = std::min(static_cast<int>(linhas.size()), erro.linha + 1);
        detalhes << "\nTrecho:\n";
        for (int i = inicio; i <= fim; ++i)
            detalhes << (i == erro.linha ? "> " : "  ") << i << " | " << linhas[i - 1] << "\n";
        const int coluna = erro.coluna > 0 ? erro.coluna : 1;
        detalhes << "    | " << std::string(static_cast<size_t>(coluna - 1), ' ') << "^\n";
    }
    detalhes << "\nMensagem: " << erro.mensagem
             << "\nExplicacao: " << erro.explicacao
             << "\nSugestao: " << erro.sugestao
             << "\nDocumentacao: https://jlscript.dev/errors/" << identificador(erro.code);
    std::cout << "\n";
    TerminalConsole::caixa(identificador(erro.code) + " - " + titulo(erro.code), detalhes.str(), ColorToken::Error);
    std::cout << "\n";
}
