#pragma once
#include <functional>
#include <string>
#include <unordered_map>
#include <thread>
#include <mutex>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <set>
#include <vector>
#include "network/http/server/request.hpp"
#include "network/http/server/response.hpp"
#include "runtime/core/native_object.hpp"

// Servidor HTTP embutido e funcional.
// Criado por criarApi(porta); rotas registradas com get/post/put/patch/remover
// (e alias pegar/postar/atualizar/modificar); iniciar() faz bind+listen e
// passa a aceitar conexoes em thread propria. Callbacks de rota recebem
// (Request, Response) e respondem com res.enviar(...)/res.json(...).
class HttpServer : public NativeObject
{
public:
    using Handler = std::function<void(const Request &, Response &)>;
    using Middleware = std::function<bool(const Request &, Response &)>;

    struct CorsOptions
    {
        std::string origin;
        std::vector<std::string> methods;
        std::vector<std::string> headers;
        bool credentials = false;
        int maxAge = 0;
        bool enabled = false;
    };

    explicit HttpServer(int porta, std::string host = "127.0.0.1");
    ~HttpServer() override;

    void get(const std::string &, Handler);
    void post(const std::string &, Handler);
    void put(const std::string &, Handler);
    void patch(const std::string &, Handler);
    void remover(const std::string &, Handler);
    void head(const std::string &, Handler);
    void options(const std::string &, Handler);
    void usar(Middleware middleware);
    void cors(CorsOptions options);
    void pegar(const std::string &rota, Handler handler) { get(rota, std::move(handler)); }
    void postar(const std::string &rota, Handler handler) { post(rota, std::move(handler)); }
    void atualizar(const std::string &rota, Handler handler) { put(rota, std::move(handler)); }
    void modificar(const std::string &rota, Handler handler) { patch(rota, std::move(handler)); }

    // Faz bind+listen e inicia o loop de aceite (nao bloqueia).
    void iniciar();
    void configurarPorta(int porta);
    std::string url() const;
    // Para o servidor e encerra a thread de aceite.
    void parar();

    // O terminal registra Ctrl+C durante o event loop do runtime. O handler
    // apenas marca a intenção; o Interpreter faz a parada/join fora do sinal.
    static void solicitarParada();
    static bool paradaSolicitada();
    static void limparParadaSolicitada();

    int porta() const;
    const std::string &host() const { return hostServidor; }
    bool executando() const;

private:
    void solicitarParadaLocal();
    void aceitarConexoes();
    void workerLoop();
    void atenderConexao(long long socketCliente);
    void liberarWinsock();
    // Copia o handler da rota para saida. Retorna false se nao houver rota.
    bool localizarRota(const std::string &metodo, const std::string &caminho,
                       Handler &saida,
                       std::unordered_map<std::string, std::string> &parametros) const;
    std::set<std::string> metodosPermitidos(const std::string &caminho) const;
    bool caminhoCorresponde(const std::string &rota, const std::string &caminho,
                            std::unordered_map<std::string, std::string> *parametros = nullptr) const;

    int portaServidor;
    std::string hostServidor;
    std::unordered_map<std::string, Handler> rotasGet, rotasPost, rotasPut, rotasPatch, rotasDelete, rotasHead, rotasOptions;
    std::vector<Middleware> middlewares;
    CorsOptions corsOptions;
    mutable std::mutex mutexRotas;
    std::thread threadServidor;
    std::vector<std::thread> workers;
    std::deque<long long> filaClientes;
    std::set<long long> socketsAtivos;
    std::mutex mutexFila;
    std::condition_variable condicaoFila;
    std::mutex mutexRuntime;
    std::size_t maxFila = 64;
    std::size_t numeroWorkers = 4;
    std::atomic<bool> ativo{false};
    std::atomic<bool> parando{false};
    // Identificador do socket de escuta (SOCKET no Windows, int no POSIX).
    std::atomic<long long> socketOuvinte{-1};
    std::atomic<bool> winsockLiberado{true};
};
