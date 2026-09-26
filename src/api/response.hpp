#pragma once
#include <string>
#include <unordered_map>

// Resposta HTTP montada pelo callback de uma rota.
class Response
{
public:
    void enviar(const std::string &);
    void json(const std::string &);

    // Define o codigo de status HTTP (100-599). Invalido vira 500.
    void status(int codigo);
    // Adiciona um cabecalho personalizado a resposta.
    void cabecalho(const std::string &nome, const std::string &valor);
    void header(const std::string &nome, const std::string &valor) { cabecalho(nome, valor); }

    int status() const;
    const std::string &conteudo() const;
    const std::unordered_map<std::string, std::string> &cabecalhos() const;
    bool ehJson() const;

private:
    int codigoStatus = 200;
    std::string resposta;
    std::unordered_map<std::string, std::string> cabecalhosExtras;
    bool respostaJson = false;
};
