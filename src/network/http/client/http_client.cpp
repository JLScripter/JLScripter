#include "network/http/client/http_client.hpp"
#include "jls_version.hpp"
#include <curl/curl.h>
#include <algorithm>
#include <chrono>
#include <cctype>
#include <limits>
#include <memory>
#include <mutex>

namespace
{
    void iniciarCurl()
    {
        static std::once_flag once;
        std::call_once(once, []
                       { curl_global_init(CURL_GLOBAL_DEFAULT); });
    }
    std::string lower(std::string value)
    {
        for (char &ch : value)
            if (ch >= 'A' && ch <= 'Z')
                ch += 'a' - 'A';
        return value;
    }
    using Url = std::unique_ptr<CURLU, decltype(&curl_url_cleanup)>;
    std::string parte(CURLU *url, CURLUPart field, unsigned flags = 0)
    {
        char *raw = nullptr;
        if (curl_url_get(url, field, &raw, flags) != CURLUE_OK)
            return {};
        std::unique_ptr<char, decltype(&curl_free)> owner(raw, &curl_free);
        return raw;
    }
    bool validarUrl(const std::string &url, CURLU *parsed)
    {
        if (url.empty() || url.size() > 16384 ||
            std::any_of(url.begin(), url.end(), [](unsigned char c)
                        { return c <= 32 || c == 127; }))
            return false;
        if (curl_url_set(parsed, CURLUPART_URL, url.c_str(), CURLU_DISALLOW_USER) != CURLUE_OK)
            return false;
        const auto scheme = lower(parte(parsed, CURLUPART_SCHEME));
        return (scheme == "http" || scheme == "https") && !parte(parsed, CURLUPART_HOST).empty();
    }
    bool headerValido(const std::string &name, const std::string &value)
    {
        if (name.empty())
            return false;
        const std::string punctuation = "!#$%&'*+-.^_`|~";
        for (unsigned char c : name)
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) &&
                punctuation.find(static_cast<char>(c)) == std::string::npos)
                return false;
        for (unsigned char c : value)
            if ((c < 32 && c != '\t') || c == 127)
                return false;
        return true;
    }
    struct Transfer
    {
        HttpResposta &result;
        const HttpOpcoes &options;
        std::size_t headerBytes = 0;
        bool bodyExceeded = false, headerExceeded = false;
    };
    std::size_t corpo(char *data, std::size_t size, std::size_t count, void *context)
    {
        auto &t = *static_cast<Transfer *>(context);
        if ((size && count > std::numeric_limits<std::size_t>::max() / size) ||
            size * count > t.options.maxResponseBytes - t.result.corpo.size())
        {
            t.bodyExceeded = true;
            return 0;
        }
        try
        {
            t.result.corpo.append(data, size * count);
            return size * count;
        }
        catch (...)
        {
            t.bodyExceeded = true;
            return 0;
        }
    }
    std::size_t cabecalho(char *data, std::size_t size, std::size_t count, void *context)
    {
        auto &t = *static_cast<Transfer *>(context);
        if ((size && count > std::numeric_limits<std::size_t>::max() / size) ||
            size * count > t.options.maxHeaderBytes - t.headerBytes)
        {
            t.headerExceeded = true;
            return 0;
        }
        const auto bytes = size * count;
        t.headerBytes += bytes;
        try
        {
            std::string line(data, bytes);
            if (line.rfind("HTTP/", 0) == 0)
                t.result.cabecalhos.clear();
            const auto colon = line.find(':');
            if (colon != std::string::npos)
            {
                auto value = line.substr(colon + 1);
                while (!value.empty() && (value.front() == ' ' || value.front() == '\t'))
                    value.erase(value.begin());
                while (!value.empty() && (value.back() == '\r' || value.back() == '\n' || value.back() == ' '))
                    value.pop_back();
                t.result.cabecalhos[lower(line.substr(0, colon))] = std::move(value);
            }
            return bytes;
        }
        catch (...)
        {
            t.headerExceeded = true;
            return 0;
        }
    }
    int progresso(void *context, curl_off_t, curl_off_t, curl_off_t, curl_off_t)
    {
        const auto &options = *static_cast<const HttpOpcoes *>(context);
        return options.cancelamento && options.cancelamento->load(std::memory_order_relaxed) ? 1 : 0;
    }
    HttpFalha classificar(CURLcode code)
    {
        switch (code)
        {
        case CURLE_OPERATION_TIMEDOUT:
            return HttpFalha::Timeout;
        case CURLE_COULDNT_RESOLVE_HOST:
        case CURLE_COULDNT_RESOLVE_PROXY:
            return HttpFalha::Dns;
        case CURLE_PEER_FAILED_VERIFICATION:
        case CURLE_SSL_CONNECT_ERROR:
        case CURLE_SSL_CERTPROBLEM:
        case CURLE_SSL_CACERT_BADFILE:
        case CURLE_SSL_ISSUER_ERROR:
            return HttpFalha::Tls;
        case CURLE_URL_MALFORMAT:
        case CURLE_UNSUPPORTED_PROTOCOL:
            return HttpFalha::Url;
        case CURLE_TOO_MANY_REDIRECTS:
            return HttpFalha::Redirect;
        case CURLE_FILESIZE_EXCEEDED:
            return HttpFalha::Corpo;
        default:
            return HttpFalha::Conexao;
        }
    }
}

bool HttpClient::separarUrl(const std::string &url, std::string &scheme, std::string &host,
                            std::string &port, std::string &path)
{
    iniciarCurl();
    Url parsed(curl_url(), &curl_url_cleanup);
    scheme.clear();
    host.clear();
    port.clear();
    path.clear();
    if (!parsed || !validarUrl(url, parsed.get()))
        return false;
    scheme = lower(parte(parsed.get(), CURLUPART_SCHEME));
    host = parte(parsed.get(), CURLUPART_HOST);
    port = parte(parsed.get(), CURLUPART_PORT, CURLU_DEFAULT_PORT);
    path = parte(parsed.get(), CURLUPART_PATH);
    const auto query = parte(parsed.get(), CURLUPART_QUERY);
    if (!query.empty())
        path += "?" + query;
    return true;
}

static HttpResposta transferir(const std::string &inputMethod, const std::string &url,
                               const std::vector<std::pair<std::string, std::string>> &headers,
                               const std::string &body, const HttpOpcoes &options)
{
    std::string method = inputMethod;
    std::transform(method.begin(), method.end(), method.begin(), [](unsigned char c)
                   { return static_cast<char>(std::toupper(c)); });
    HttpResposta result;
    result.url = url;
    const auto began = std::chrono::steady_clock::now();
    auto fail = [&](HttpFalha reason, const char *message)
    {
        result.falha = reason;
        result.erro = message;
        result.tempoMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began).count();
        return result;
    };
    std::string scheme, host, port, path;
    if (!HttpClient::separarUrl(url, scheme, host, port, path) || (options.somenteHttps && scheme != "https"))
        return fail(HttpFalha::Url, "URL invalida: use HTTP/HTTPS sem credenciais na URL.");
    if (method.empty() || method.size() > 20 || !std::all_of(method.begin(), method.end(), [](unsigned char c)
                                                             { return c >= 'A' && c <= 'Z'; }))
        return fail(HttpFalha::Url, "Metodo HTTP invalido.");
    if (options.timeoutMs <= 0 || !options.maxResponseBytes || !options.maxHeaderBytes || options.maxRedirects < 0 || options.maxRedirects > 20)
        return fail(HttpFalha::Url, "Configuracao HTTP invalida.");
    if (body.size() > options.maxRequestBytes)
        return fail(HttpFalha::Corpo, "Corpo de requisicao excede o limite.");
    if (!headerValido("User-Agent", options.userAgent))
        return fail(HttpFalha::Cabecalho, "User-Agent invalido.");
    std::size_t headerSize = 0;
    for (const auto &entry : headers)
    {
        if (!headerValido(entry.first, entry.second))
            return fail(HttpFalha::Cabecalho, "Cabecalho HTTP invalido.");
        if (entry.first.size() + entry.second.size() + 4 > options.maxHeaderBytes - headerSize)
            return fail(HttpFalha::Cabecalho, "Cabecalhos de requisicao excedem o limite.");
        headerSize += entry.first.size() + entry.second.size() + 4;
    }
    if (options.cancelamento && options.cancelamento->load())
        return fail(HttpFalha::Cancelada, "Requisicao cancelada.");
    iniciarCurl();
    std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> handle(curl_easy_init(), &curl_easy_cleanup);
    if (!handle)
        return fail(HttpFalha::Conexao, "Nao foi possivel criar cliente HTTP.");
    CURL *curl = handle.get();
    curl_slist *rawHeaders = nullptr;
    for (const auto &header : headers)
    {
        auto *next = curl_slist_append(rawHeaders, (header.first + ": " + header.second).c_str());
        if (!next)
        {
            curl_slist_free_all(rawHeaders);
            return fail(HttpFalha::Cabecalho, "Nao foi possivel preparar cabecalhos.");
        }
        rawHeaders = next;
    }
    std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headerOwner(rawHeaders, &curl_slist_free_all);
    Transfer transfer{result, options};
    const std::string agent = options.userAgent.empty() ? "JLScript/" JLS_VERSION : options.userAgent;
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    if (options.disableProxy) curl_easy_setopt(curl, CURLOPT_PROXY, "");
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, options.somenteHttps ? "https" : "http,https");
    curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS_STR, scheme == "https" ? "https" : "http,https");
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, options.maxRedirects);
    curl_easy_setopt(curl, CURLOPT_UNRESTRICTED_AUTH, 0L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, options.timeoutMs);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, std::min(10000L, options.timeoutMs));
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
#ifdef _WIN32
    curl_easy_setopt(curl, CURLOPT_SSL_OPTIONS, static_cast<long>(CURLSSLOPT_NATIVE_CA));
    curl_easy_setopt(curl, CURLOPT_CAINFO, static_cast<const char *>(nullptr));
    curl_easy_setopt(curl, CURLOPT_CAPATH, static_cast<const char *>(nullptr));
#endif
    curl_easy_setopt(curl, CURLOPT_USERAGENT, agent.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, rawHeaders);
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, method.c_str());
    if (!body.empty() || method == "POST" || method == "PUT" || method == "PATCH")
    {
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.data());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(body.size()));
    }
    if (method == "HEAD")
        curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXFILESIZE_LARGE, static_cast<curl_off_t>(options.maxResponseBytes));
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, &corpo);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &transfer);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, &cabecalho);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, &transfer);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, &progresso);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &options);
    const CURLcode code = curl_easy_perform(curl);
    long status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    result.status = static_cast<int>(status);
    char *effective = nullptr;
    if (curl_easy_getinfo(curl, CURLINFO_EFFECTIVE_URL, &effective) == CURLE_OK && effective)
        result.url = effective;
    if (code != CURLE_OK)
    {
        if (options.cancelamento && options.cancelamento->load())
            return fail(HttpFalha::Cancelada, "Requisicao cancelada.");
        if (transfer.bodyExceeded)
            return fail(HttpFalha::Corpo, "Resposta excedeu o limite de bytes.");
        if (transfer.headerExceeded)
            return fail(HttpFalha::Cabecalho, "Cabecalhos da resposta excederam o limite.");
        return fail(classificar(code), curl_easy_strerror(code));
    }
    result.tempoMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began).count();
    return result;
}

HttpResposta HttpClient::solicitar(const std::string &method, const std::string &url,
                                   const std::vector<std::pair<std::string, std::string>> &headers, const std::string &body, const HttpOpcoes &options)
{
    const auto began = std::chrono::steady_clock::now();
    auto cfg = options;
    std::string next = url, verb = method, payload = body;
    std::transform(verb.begin(), verb.end(), verb.begin(), [](unsigned char c)
                   { return static_cast<char>(std::toupper(c)); });
    auto activeHeaders = headers;
    HttpResposta result;
    for (long count = 0;; ++count)
    {
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began).count();
        cfg.timeoutMs = options.timeoutMs - static_cast<long>(elapsed);
        if (cfg.timeoutMs <= 0)
        {
            result.falha = HttpFalha::Timeout;
            result.erro = "Tempo limite da requisicao excedido.";
            break;
        }
        result = transferir(verb, next, activeHeaders, payload, cfg);
        const auto location = result.cabecalhos.find("location");
        if (!result.sucesso() || !options.redirects || location == result.cabecalhos.end() ||
            (result.status != 301 && result.status != 302 && result.status != 303 && result.status != 307 && result.status != 308))
            break;
        if (count >= options.maxRedirects)
        {
            result.falha = HttpFalha::Redirect;
            result.erro = "Limite de redirecionamentos excedido.";
            break;
        }
        Url current(curl_url(), &curl_url_cleanup), target(curl_url(), &curl_url_cleanup);
        if (!current || !target || !validarUrl(next, current.get()) || !validarUrl(next, target.get()) ||
            curl_url_set(target.get(), CURLUPART_URL, location->second.c_str(), CURLU_DISALLOW_USER) != CURLUE_OK)
        {
            result.falha = HttpFalha::Url;
            result.erro = "URL de redirecionamento invalida.";
            break;
        }
        const auto destination = parte(target.get(), CURLUPART_URL);
        if (!validarUrl(destination, target.get()))
        {
            result.falha = HttpFalha::Url;
            result.erro = "Protocolo de redirecionamento nao permitido.";
            break;
        }
        const bool sameOrigin = lower(parte(current.get(), CURLUPART_SCHEME)) == lower(parte(target.get(), CURLUPART_SCHEME)) &&
                                lower(parte(current.get(), CURLUPART_HOST)) == lower(parte(target.get(), CURLUPART_HOST)) &&
                                parte(current.get(), CURLUPART_PORT, CURLU_DEFAULT_PORT) == parte(target.get(), CURLUPART_PORT, CURLU_DEFAULT_PORT);
        if (!sameOrigin)
        {
            const bool downgrade = lower(parte(current.get(), CURLUPART_SCHEME)) == "https" && lower(parte(target.get(), CURLUPART_SCHEME)) != "https";
            if (options.sameOriginRedirects || downgrade || !payload.empty() || (verb != "GET" && verb != "HEAD"))
            {
                result.falha = HttpFalha::Redirect;
                result.erro = "Redirecionamento para outra origem bloqueado para proteger dados e cabecalhos.";
                break;
            }
            // Legacy/package GET may follow a new origin, but never forwards
            // Authorization, cookies or arbitrary custom headers to it.
            activeHeaders.clear();
        }
        if ((result.status == 303 && verb != "HEAD") || ((result.status == 301 || result.status == 302) && lower(verb) == "post"))
        {
            verb = "GET";
            payload.clear();
        }
        next = destination;
    }
    result.tempoMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began).count();
    return result;
}

HttpResposta HttpClient::obter(const std::string &url) { return solicitar("GET", url); }
HttpResposta HttpClient::obter(const std::string &url, std::size_t limit)
{
    HttpOpcoes options;
    options.maxResponseBytes = limit;
    options.somenteHttps = true;
    options.timeoutMs = 120000;
    options.userAgent = "JLScript-PackageManager";
    return solicitar("GET", url, {}, "", options);
}
HttpResposta HttpClient::enviarJson(const std::string &url, const std::string &body)
{
    return solicitar("POST", url, {{"Content-Type", "application/json; charset=utf-8"}}, body);
}
HttpResposta HttpClient::enviar(const std::string &url, const std::string &body)
{
    return solicitar("POST", url, {}, body);
}
