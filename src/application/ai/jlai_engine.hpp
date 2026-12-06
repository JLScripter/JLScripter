#pragma once

#include <string>
#include <vector>

struct JlaiResponse
{
    bool sucesso = false;
    std::string resposta;
    std::string erroDetalhe;
    int exitCode = 0;
    std::string atividade;
    std::string debugDetalhe;
    std::string tipoResposta = "conversation";
    std::string comandoId;
    bool comandoSucesso = true;
};

class JlaiEngine
{
public:
    static int configurar();
    static int executarComando(const std::vector<std::string>& argumentos);
    static std::string obterNome();
    static std::string obterAvatar();
    static std::string obterPrompt();

    static JlaiResponse consultar(
        const std::string& pergunta,
        const std::string& contextoAdicional = "",
        bool debug = false
    );
    static JlaiResponse explicarUltimoErro();
    static bool estaDisponivel();
    static std::string obterVersaoInfo();
    static std::string obterStatusInfo();
    static JlaiResponse verificarStatus();
};
