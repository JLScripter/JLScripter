#include "network/http/server/response.hpp"

#include <algorithm>
#include <cctype>
#include <stdexcept>

void Response::enviar(const std::string &valor)
{
    if (finalizada || corpoIniciado)
        throw std::runtime_error("ResponseStateError: a resposta ja foi iniciada ou finalizada.");
    resposta = valor;
    corpoIniciado = true;
    finalizada = true;
}

void Response::json(const std::string &valor)
{
    if (finalizada || corpoIniciado)
        throw std::runtime_error("ResponseStateError: a resposta ja foi iniciada ou finalizada.");
    resposta = valor;
    respostaJson = true;
    corpoIniciado = true;
    finalizada = true;
}

void Response::stream(const std::string &valor)
{
    if (finalizada)
        throw std::runtime_error("ResponseStateError: a resposta ja foi finalizada.");
    if (!escreverHeaders || !escreverChunk)
        throw std::runtime_error("Streaming HTTP indisponivel nesta resposta.");
    if (!cabecalhosEnviados)
    {
        modoStreaming = true;
        escreverHeaders(*this);
        cabecalhosEnviados = true;
    }
    corpoIniciado = true;
    if (!valor.empty())
        escreverChunk(valor, false);
}

void Response::finalizar()
{
    if (finalizada)
        throw std::runtime_error("ResponseStateError: a resposta ja foi finalizada.");
    if (modoStreaming)
    {
        escreverChunk("", true);
        finalizada = true;
        return;
    }
    resposta.clear();
    corpoIniciado = true;
    finalizada = true;
}

void Response::arquivo(const std::string &caminho)
{
    if (finalizada || corpoIniciado)
        throw std::runtime_error("ResponseStateError: a resposta ja foi iniciada ou finalizada.");
    if (caminho.empty())
        throw std::runtime_error("res.file(caminho) exige um caminho nao vazio.");
    caminhoArquivo = caminho;
    corpoIniciado = true;
    finalizada = true;
}

void Response::status(int codigo)
{
    if (cabecalhosEnviados || finalizada)
        throw std::runtime_error("ResponseStateError: nao e permitido alterar status depois do envio.");
    if (codigo < 100 || codigo > 599)
        codigo = 500;
    codigoStatus = codigo;
}

void Response::cabecalho(const std::string &nome, const std::string &valor)
{
    if (cabecalhosEnviados || finalizada)
        throw std::runtime_error("ResponseStateError: nao e permitido alterar cabecalhos depois do envio.");
    if (nome.empty())
        return;
    const bool nomeValido = std::all_of(nome.begin(), nome.end(), [](unsigned char c)
                                        { return std::isalnum(c) || c == '-'; });
    if (!nomeValido || valor.find_first_of("\r\n") != std::string::npos)
        throw std::runtime_error("Cabecalho HTTP invalido: nome ou valor contem caracteres proibidos.");
    cabecalhosExtras[nome] = valor;
}

int Response::status() const { return codigoStatus; }
const std::string &Response::conteudo() const { return resposta; }
const std::unordered_map<std::string, std::string> &Response::cabecalhos() const { return cabecalhosExtras; }
bool Response::ehJson() const { return respostaJson; }

void Response::configurarStreaming(HeaderWriter headerWriter, ChunkWriter chunkWriter)
{
    escreverHeaders = std::move(headerWriter);
    escreverChunk = std::move(chunkWriter);
}
