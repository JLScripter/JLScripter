#pragma once
#include <string>
#include <unordered_map>

// Requisicao HTTP recebida pelo servidor embutido.
class Request
{
public:
    // Campos publicos por compatibilidade com usos existentes.
    std::string metodo;              // GET, POST, PUT, PATCH, DELETE
    std::string caminho;             // /rota?parametro=valor
    std::string corpo;               // corpo bruto (vazio se nao houver)
    std::unordered_map<std::string, std::string> cabecalhos;

    const std::string &body() const { return corpo; }
    const std::string &method() const { return metodo; }
    const std::string &path() const { return caminho; }
    const std::string &metodoTexto() const { return metodo; }
    const std::string &caminhoTexto() const { return caminho; }

    // Consulta um cabecalho pelo nome (case-insensitive).
    std::string header(const std::string &nome) const;
};
