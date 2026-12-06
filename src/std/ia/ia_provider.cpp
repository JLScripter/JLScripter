#include "std/ia/ia_provider.hpp"
#include "network/http/client/http_client.hpp"
#include "platform/external_process.hpp"
#include "runtime/concurrency/cancellation.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include "std/json/json_parser.hpp"
#include <openssl/rand.h>
#include <algorithm>
#include <array>
#include <cstdlib>
#include <fstream>
#include <thread>

namespace fs = std::filesystem;
namespace {
std::string environment(const char *key, const char *fallback = "") {
    const char *value = std::getenv(key);
    return value && *value ? value : fallback;
}

std::string secret() {
    std::array<unsigned char, 24> bytes{};
    if (RAND_bytes(bytes.data(), bytes.size()) != 1)
        throw std::runtime_error("IaBackendError: gerador aleatorio indisponivel.");
    constexpr char hex[] = "0123456789abcdef";
    std::string result;
    for (const auto byte : bytes) { result += hex[byte >> 4]; result += hex[byte & 15]; }
    return result;
}
Value requiredField(const Value &object, const std::string &key, ValueType type) {
    if (object.tipo == ValueType::OBJECT && object.objeto->existe(key)) {
        const auto field = object.objeto->obter(key);
        if (field.tipo == type) return field;
    }
    throw std::runtime_error("IaProviderError: resposta sem o campo esperado: " + key);
}
}

IaModel::IaModel(Backend backend, const std::string &id) : NativeObject("IaModel"), kind(backend), model(id) {
    if (id.empty() || id.size() > 4096 || id.find('\0') != std::string::npos)
        throw std::runtime_error("IaModelError: identificador do modelo invalido.");
    if (kind == Backend::Gguf) {
        file = fs::weakly_canonical(fs::absolute(fs::u8path(id)));
        if (!fs::is_regular_file(file) || file.extension() != ".gguf")
            throw std::runtime_error("IaModelError: selecione um arquivo .gguf existente.");
        std::ifstream input(file, std::ios::binary);
        char magic[4];
        if (!input.read(magic, sizeof(magic)) || std::string(magic, 4) != "GGUF")
            throw std::runtime_error("IaModelError: cabecalho GGUF invalido.");
        model = "jls-" + secret();
        loopback = true;
        return;
    }
    const bool api = kind == Backend::Api;
    endpoint = api ? environment("JLS_IA_API_URL") : environment("JLS_IA_OLLAMA_URL", "http://127.0.0.1:11434");
    key = environment(api ? "JLS_IA_API_KEY" : "JLS_IA_OLLAMA_KEY");
    while (!endpoint.empty() && endpoint.back() == '/') endpoint.pop_back();
    std::string scheme, host, port, path;
    if (endpoint.find_first_of("?#") != std::string::npos ||
        !HttpClient::separarUrl(endpoint, scheme, host, port, path))
        throw std::runtime_error("IaConfigError: confira o endereco do provedor em JLS_IA_API_URL ou JLS_IA_OLLAMA_URL.");
    loopback = host == "127.0.0.1" || host == "localhost" || host == "[::1]";
    if (!loopback && scheme != "https")
        throw std::runtime_error("IaConfigError: o provedor remoto exige HTTPS.");
    if (api && endpoint.size() >= 3 && endpoint.substr(endpoint.size()-3) == "/v1")
        endpoint.resize(endpoint.size()-3);
}

IaModel::~IaModel() { unload(); }
void IaModel::unload() {
    if (stop) *stop = true;
    if (process.valid()) process.wait();
    process = {};
    stop.reset();
    if (kind == Backend::Gguf) endpoint.clear();
}

Value IaModel::request(const std::string &route, const Value &body, long timeout) const {
    if (endpoint.empty()) throw std::runtime_error("IaBackendError: modelo local descarregado.");
    HttpOpcoes options;
    options.timeoutMs = timeout;
    options.redirects = false;
    options.disableProxy = loopback;
    options.maxResponseBytes = 4 * 1024 * 1024;
    options.maxRequestBytes = 2 * 1024 * 1024;
    if (auto scope = jls::cancellation::Scope::current) options.cancelamento = scope->signal;
    std::vector<std::pair<std::string,std::string>> headers{{"Content-Type","application/json"}};
    if (!key.empty()) headers.emplace_back("Authorization", "Bearer " + key);
    const bool get = body.tipo == ValueType::NULL_VALUE;
    auto result = HttpClient::solicitar(get ? "GET" : "POST", endpoint + route, headers,
                                        get ? "" : jsonStringificar(body), options);
    if (!result.sucesso() || result.status < 200 || result.status >= 300)
        throw std::runtime_error("IaProviderError: falha ao consultar o provedor (HTTP " +
                                 std::to_string(result.status) + ").");
    return jsonParsear(result.corpo);
}

Value IaModel::models() const {
    const bool ollama = kind == Backend::Ollama;
    const auto document = request(ollama ? "/api/tags" : "/v1/models", Value::null(), 3000);
    const auto rows = requiredField(document, ollama ? "models" : "data", ValueType::LISTA);
    auto names = std::make_shared<List>();
    for (const auto &row : rows.lista->valores)
        names->adicionar(requiredField(row, ollama ? "name" : "id", ValueType::STRING));
    return Value::fromOwnedLista(names);
}

void IaModel::load(int context, int threads) {
    if (kind != Backend::Gguf) return;
    using namespace std::chrono;
    if (process.valid() && process.wait_for(milliseconds(0)) != std::future_status::ready) {
        if (loadedContext != context || loadedThreads != threads)
            throw std::runtime_error("IaConfigError: descarregue o modelo antes de alterar contexto ou threads.");
        return;
    }
    unload();
    const auto executable = fs::u8path(environment("JLS_AI_LLAMA_SERVER"));
    if (!executable.is_absolute() || !fs::is_regular_file(executable))
        throw std::runtime_error("IaBackendError: configure JLS_AI_LLAMA_SERVER com o caminho absoluto do llama-server.");
    loadedContext = context;
    loadedThreads = threads;
    for (int attempt = 0; attempt < 3; ++attempt) {
        const auto port = 49152 + std::stoul(secret().substr(0,4), nullptr, 16) % 16384;
        endpoint = "http://127.0.0.1:" + std::to_string(port);
        key = secret();
        const std::vector<std::string> args{"-m", file.u8string(), "--alias", model, "--host", "127.0.0.1",
            "--port", std::to_string(port), "--api-key", key, "--ctx-size", std::to_string(context),
            "--threads", std::to_string(threads), "--parallel", "1", "--offline", "--no-webui"};
        stop = std::make_shared<std::atomic<bool>>(false);
        process = std::async(std::launch::async, [program=executable.u8string(), args, signal=stop] {
            ExternalProcess::executar(program, args, 0, [signal] {return signal->load();});
        });
        try {
            auto deadline = steady_clock::now() + seconds(90);
            while (steady_clock::now() < deadline && process.wait_for(milliseconds(120)) != std::future_status::ready) {
                jls::cancellation::check();
                try {
                    const auto names = models();
                    for (const auto &name : names.lista->valores)
                        if (name.texto == model) return;
                } catch (const std::runtime_error &) { /* The server is loading the model. */ }
            }
        } catch (...) { unload(); throw; }
        unload();
    }
    throw std::runtime_error("IaBackendError: llama-server nao carregou o GGUF. Verifique a versao, a memoria e o arquivo.");
}
