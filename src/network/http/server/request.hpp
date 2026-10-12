#pragma once
#include <string>
#include <unordered_map>
#include <memory>
#include <vector>

class UploadedFile;

// Requisicao HTTP recebida pelo servidor embutido.
class Request
{
public:
    // Campos publicos por compatibilidade com usos existentes.
    std::string metodo;              // GET, POST, PUT, PATCH, DELETE
    std::string caminho;             // caminho sem query string, ex.: /usuarios/42
    std::string url;                 // alvo original, ex.: /usuarios/42?ativo=true
    std::string corpo;               // corpo bruto (vazio se nao houver)
    std::unordered_map<std::string, std::string> cabecalhos;
    std::unordered_map<std::string, std::string> parametros;
    std::unordered_map<std::string, std::string> consulta;
    std::unordered_map<std::string, std::string> formulario;
    std::unordered_map<std::string, std::vector<std::shared_ptr<UploadedFile>>> arquivos;
    std::string versaoHttp;
    std::string enderecoRemoto;
    bool manterConexao = false;

    const std::string &body() const { return corpo; }
    const std::string &method() const { return metodo; }
    const std::string &path() const { return caminho; }
    const std::string &originalUrl() const { return url; }
    const std::string &metodoTexto() const { return metodo; }
    const std::string &caminhoTexto() const { return caminho; }

    // Consulta um cabecalho pelo nome (case-insensitive).
    std::string header(const std::string &nome) const;
    std::string param(const std::string &nome) const;
    std::string query(const std::string &nome) const;
    std::string form(const std::string &nome) const;
    std::shared_ptr<UploadedFile> file(const std::string &nome) const;
    std::vector<std::shared_ptr<UploadedFile>> files() const;
};
