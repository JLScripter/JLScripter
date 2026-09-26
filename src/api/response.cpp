#include "response.hpp"

#include <algorithm>
#include <cctype>
#include <stdexcept>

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
    const bool nomeValido = std::all_of(nome.begin(), nome.end(), [](unsigned char c) {
        return std::isalnum(c) || c == '-';
    });
    if (!nomeValido || valor.find_first_of("\r\n") != std::string::npos)
        throw std::runtime_error("Cabecalho HTTP invalido: nome ou valor contem caracteres proibidos.");
    cabecalhosExtras[nome] = valor;
}

int Response::status() const { return codigoStatus; }
const std::string &Response::conteudo() const { return resposta; }
const std::unordered_map<std::string, std::string> &Response::cabecalhos() const { return cabecalhosExtras; }
bool Response::ehJson() const { return respostaJson; }
