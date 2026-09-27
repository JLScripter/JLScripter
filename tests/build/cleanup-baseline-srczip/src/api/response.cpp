#include "response.hpp"

void Response::enviar(const std::string &valor)
{
    resposta = valor;
}

void Response::json(const std::string &valor)
{
    resposta = valor;
    respostaJson = true;
}

void Response::status(int codigo)
{
    if (codigo < 100 || codigo > 599)
        codigo = 500;
    codigoStatus = codigo;
}

void Response::cabecalho(const std::string &nome, const std::string &valor)
{
    if (nome.empty())
        return;
    cabecalhosExtras[nome] = valor;
}

int Response::status() const { return codigoStatus; }
const std::string &Response::conteudo() const { return resposta; }
const std::unordered_map<std::string, std::string> &Response::cabecalhos() const { return cabecalhosExtras; }
bool Response::ehJson() const { return respostaJson; }
