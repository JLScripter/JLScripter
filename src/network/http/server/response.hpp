#pragma once
#include <string>
#include <unordered_map>
#include <functional>

// Resposta HTTP montada pelo callback de uma rota.
class Response
{
public:
    void enviar(const std::string &);
    void json(const std::string &);
    void stream(const std::string &);
    void finalizar();
    void arquivo(const std::string &caminho);

    // Define o codigo de status HTTP (100-599). Invalido vira 500.
    void status(int codigo);
    // Adiciona um cabecalho personalizado a resposta.
    void cabecalho(const std::string &nome, const std::string &valor);
    void header(const std::string &nome, const std::string &valor) { cabecalho(nome, valor); }

    int status() const;
    const std::string &conteudo() const;
    const std::unordered_map<std::string, std::string> &cabecalhos() const;
    bool ehJson() const;
    bool headersSent() const { return cabecalhosEnviados; }
    bool bodyStarted() const { return corpoIniciado; }
    bool finished() const { return finalizada; }
    bool streaming() const { return modoStreaming; }
    const std::string &filePath() const { return caminhoArquivo; }

    using HeaderWriter = std::function<void(const Response &)>;
    using ChunkWriter = std::function<void(const std::string &, bool)>;
    void configurarStreaming(HeaderWriter headerWriter, ChunkWriter chunkWriter);
    void marcarHeadersEnviados() { cabecalhosEnviados = true; }

private:
    int codigoStatus = 200;
    std::string resposta;
    std::unordered_map<std::string, std::string> cabecalhosExtras;
    bool respostaJson = false;
    bool cabecalhosEnviados = false;
    bool corpoIniciado = false;
    bool finalizada = false;
    bool modoStreaming = false;
    std::string caminhoArquivo;
    HeaderWriter escreverHeaders;
    ChunkWriter escreverChunk;
};
