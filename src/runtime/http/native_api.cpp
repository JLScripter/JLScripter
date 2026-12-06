#include "runtime/http/native_api.hpp"
#include "runtime/http/api_contract.hpp"
#include "runtime/concurrency/async_value.hpp"
#include "runtime/core/error_value.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/object.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/byte_buffer.hpp"
#include "runtime/core/function_spec.hpp"
#include "runtime/text/utf8.hpp"
#include "network/http/client/http_client.hpp"
#include "std/json/json_parser.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <set>

namespace
{
    std::string lower(std::string s)
    {
        for (auto &c : s)
            if (c >= 'A' && c <= 'Z')
                c = static_cast<char>(c + 32);
        return s;
    }
    std::string upper(std::string s)
    {
        for (auto &c : s)
            if (c >= 'a' && c <= 'z')
                c = static_cast<char>(c - 32);
        return s;
    }
    std::string safeUrl(const std::string &url)
    {
        auto result = url.substr(0, url.find_first_of("?#"));
        const auto scheme = result.find("://"), at = result.find('@');
        if (scheme != std::string::npos && at != std::string::npos && at > scheme)
            result.erase(scheme + 3, at - scheme - 2);
        return result;
    }
    [[noreturn]] void fail(const std::string &type, const std::string &message, const std::string &url = "", const std::string &method = "", int status = 0)
    {
        ErrorInfo info;
        info.type = type;
        info.message = message;
        info.url = safeUrl(url);
        info.method = method;
        info.status = status;
        info.code = JLErrorCode::HTTP;
        throw ValueError(errorValue(std::move(info)));
    }
    std::string text(const Value &value, const std::string &label)
    {
        if (value.tipo != ValueType::STRING)
            fail(label == "url" ? "ApiUrlError" : "ApiBodyError", label + " deve ser texto.");
        return value.texto;
    }
    std::string encode(const std::string &s)
    {
        static constexpr char hex[] = "0123456789ABCDEF";
        std::string out;
        for (unsigned char c : s)
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~')
                out += static_cast<char>(c);
            else
            {
                out += '%';
                out += hex[c >> 4];
                out += hex[c & 15];
            }
        return out;
    }
    bool plain(const Value &v)
    {
        return v.tipo == ValueType::STRING || v.tipo == ValueType::NUMBER || v.tipo == ValueType::BOOLEAN || v.tipo == ValueType::NULL_VALUE;
    }
    void jsonBody(const Value &v, unsigned depth = 0)
    {
        if (depth >= 128) fail("ApiBodyError", "Corpo JSON ciclico ou acima de 128 niveis.");
        if (v.tipo == ValueType::STRING)
        {
            if (!jls::utf8::valid(v.texto)) fail("ApiBodyError", "Texto JSON exige UTF-8 valido.");
            return;
        }
        if (v.tipo == ValueType::NUMBER)
        {
            if (!std::isfinite(v.numero)) fail("ApiBodyError", "JSON nao aceita numero nao finito.");
            return;
        }
        if (v.tipo == ValueType::NULL_VALUE || v.tipo == ValueType::BOOLEAN) return;
        if (v.tipo == ValueType::LISTA && v.lista)
        {
            for (const auto &item : v.lista->valores) jsonBody(item, depth + 1);
            return;
        }
        if (v.tipo == ValueType::OBJECT && v.objeto)
        {
            for (const auto &item : v.objeto->itens())
            {
                if (!jls::utf8::valid(item.first)) fail("ApiBodyError", "Chave JSON exige UTF-8 valido.");
                jsonBody(item.second, depth + 1);
            }
            return;
        }
        fail("ApiBodyError", "Corpo JSON aceita apenas Object, List e primitivos JSON.");
    }
    struct Config
    {
        HttpOpcoes transport;
        std::map<std::string, std::string> headers;
        std::map<std::string, std::vector<std::string>> query;
        Config() { transport.sameOriginRedirects = true; }
    };
    long integer(const Value &v, const std::string &name, long max)
    {
        const double n = v.tipo == ValueType::DURATION ? static_cast<double>(v.duracaoMs) : v.numero;
        if ((v.tipo != ValueType::NUMBER && v.tipo != ValueType::DURATION) || !std::isfinite(n) || n < 1 || n > max || std::floor(n) != n)
            fail("ApiBodyError", name + " exige inteiro positivo dentro do limite.");
        return static_cast<long>(n);
    }
    void configure(Config &cfg, const Value &value, bool envelope = false)
    {
        if (value.tipo != ValueType::OBJECT || !value.objeto)
            fail("ApiBodyError", "Configuracao exige Object.");
        for (const auto &entry : value.objeto->itens())
        {
            const auto &key = entry.first;
            const auto &v = entry.second;
            if (envelope && (key == "body" || key == "corpo" || key == "url" || key == "method" || key == "metodo"))
                continue;
            if (key == "headers" || key == "cabecalhos")
            {
                if (v.tipo != ValueType::OBJECT)
                    fail("ApiHeaderError", "headers exige Object de textos.");
                for (const auto &header : v.objeto->itens())
                {
                    const auto name = lower(header.first);
                    if (name.empty() || name.find_first_not_of("!#$%&'*+-.^_`|~0123456789abcdefghijklmnopqrstuvwxyz") != std::string::npos || header.second.tipo != ValueType::STRING)
                        fail("ApiHeaderError", "Nome ou valor de cabecalho invalido.");
                    for (unsigned char c : header.second.texto)
                        if (c < 32 && c != '\t')
                            fail("ApiHeaderError", "Cabecalho contem caractere de controle.");
                    if (header.second.texto.find(static_cast<char>(127)) != std::string::npos)
                        fail("ApiHeaderError", "Cabecalho contem caractere de controle.");
                    cfg.headers[name] = header.second.texto;
                }
            }
            else if (key == "query")
            {
                if (v.tipo != ValueType::OBJECT)
                    fail("ApiUrlError", "query exige Object.");
                for (const auto &item : v.objeto->itens())
                {
                    std::vector<std::string> values;
                    const auto append = [&](const Value &x)
                    {if(!plain(x))fail("ApiUrlError","query aceita primitivos ou listas de primitivos.");values.push_back(x.toString()); };
                    if (item.second.tipo == ValueType::LISTA)
                        for (const auto &x : item.second.lista->valores)
                            append(x);
                    else
                        append(item.second);
                    cfg.query[item.first] = std::move(values);
                }
            }
            else if (key == "timeout")
                cfg.transport.timeoutMs = integer(v, key, 600000);
            else if (key == "maxResponseBytes")
                cfg.transport.maxResponseBytes = static_cast<std::size_t>(integer(v, key, 64 * 1024 * 1024));
            else if (key == "maxRequestBytes")
                cfg.transport.maxRequestBytes = static_cast<std::size_t>(integer(v, key, 64 * 1024 * 1024));
            else if (key == "redirects" || key == "redirecionar")
            {
                if (v.tipo != ValueType::BOOLEAN)
                    fail("ApiBodyError", "redirects exige booleano.");
                cfg.transport.redirects = v.booleano;
            }
            else if (key == "maxRedirects")
            {
                if (v.tipo != ValueType::NUMBER || v.numero < 0 || v.numero > 20 || std::floor(v.numero) != v.numero)
                    fail("ApiBodyError", "maxRedirects deve estar entre 0 e 20.");
                cfg.transport.maxRedirects = static_cast<long>(v.numero);
            }
            else
                fail("ApiBodyError", "Configuracao desconhecida: " + key);
        }
        std::size_t bytes = 0;
        for (const auto &h : cfg.headers)
            bytes += h.first.size() + h.second.size() + 4;
        if (bytes > cfg.transport.maxHeaderBytes)
            fail("ApiHeaderError", "Cabecalhos excedem 64 KiB.");
    }
    void validUrl(const std::string &url)
    {
        std::string scheme, host, port, path;
        if (url.size() > 16384 || !HttpClient::separarUrl(url, scheme, host, port, path))
            fail("ApiUrlError", "URL HTTP/HTTPS invalida.", url);
    }
    std::string join(const std::string &base, const std::string &endpoint)
    {
        if (endpoint.empty())
            return base;
        if (endpoint.find("://") != std::string::npos)
        {
            validUrl(endpoint);
            return endpoint;
        }
        if (base.find_first_of("?#") != std::string::npos)
            fail("ApiUrlError", "Base com query/fragmento nao pode receber endpoint; use query na configuracao.", base);
        auto url = base;
        while (!url.empty() && url.back() == '/')
            url.pop_back();
        const auto first = endpoint.find_first_not_of('/');
        return url + "/" + (first == std::string::npos ? "" : endpoint.substr(first));
    }
    std::string withQuery(std::string url, const Config &cfg)
    {
        const auto fragment = url.find('#');
        if (fragment != std::string::npos)
            url.erase(fragment);
        for (const auto &item : cfg.query)
            for (const auto &value : item.second)
                url += (url.find('?') == std::string::npos ? "?" : "&") + encode(item.first) + "=" + encode(value);
        validUrl(url);
        return url;
    }
    class ApiResponse final : public NativeObject
    {
        HttpResposta response;
        std::string method, mime;
        Value data, headers, json;
        bool parsed = false;
        Value parse()
        {
            if (!parsed)
            {
                try
                {
                    json = jsonParsear(response.corpo);
                    parsed = true;
                }
                catch (const std::exception &)
                {
                    fail("ApiJsonError", "Resposta nao contem JSON valido.", response.url, method, response.status);
                }
            }
            return json;
        }

    public:
        ApiResponse(HttpResposta r, std::string m) : NativeObject("ApiResponse"), response(std::move(r)), method(std::move(m))
        {
            auto object = std::make_shared<Object>(true);
            for (const auto &h : response.cabecalhos)
                object->definir(h.first, Value::fromString(h.second));
            object->congelar();
            headers = Value::fromOwnedObject(object);
            const auto found = response.cabecalhos.find("content-type");
            mime = found == response.cabecalhos.end() ? "" : lower(found->second.substr(0, found->second.find(';')));
            while (!mime.empty() && (mime.back() == ' ' || mime.back() == '\t')) mime.pop_back();
            if (response.status == 204 || response.corpo.empty())
                data = Value::null();
            else if (mime == "application/json" || (mime.size() > 5 && mime.substr(mime.size() - 5) == "+json"))
                data = parse();
            else if (mime.rfind("text/", 0) == 0 || mime == "application/xml" || mime == "application/javascript")
            {
                if (!jls::utf8::valid(response.corpo))
                    fail("ApiBodyError", "Resposta de texto nao e UTF-8 valido.", response.url, method, response.status);
                data = Value::fromString(response.corpo);
            }
            else
                data = Value::fromBytes(std::vector<std::uint8_t>(response.corpo.begin(), response.corpo.end()));
        }
        std::string representar() const override { return "<ApiResponse " + std::to_string(response.status) + ">"; }
        std::string paraJson() const override { fail("ApiBodyError", "ApiResponse nao e JSON; serialize res.dados."); }
        bool possuiPropriedade(const std::string &n) const override
        {
            return ApiContract::contains("ApiResponse", n, "property");
        }
        Value obterPropriedade(const std::string &n) const override
        {
            if (n == "status")
                return Value::fromNumber(response.status);
            if (n == "ok")
                return Value::fromBoolean(response.status >= 200 && response.status < 300);
            if (n == "url")
                return Value::fromString(response.url);
            if (n == "metodo" || n == "method")
                return Value::fromString(method);
            if (n == "headers")
                return headers;
            if (n == "tipo" || n == "type")
                return Value::fromString(mime);
            if (n == "tamanho" || n == "size")
                return Value::fromNumber(static_cast<double>(response.corpo.size()));
            if (n == "tempo" || n == "time")
                return Value::fromNumber(static_cast<double>(response.tempoMs));
            if (n == "dados" || n == "data")
                return data;
            return NativeObject::obterPropriedade(n);
        }
        bool possuiMetodo(const std::string &n) const override { return ApiContract::contains("ApiResponse", n, "method"); }
        Value executarMetodo(const std::string &n, const std::vector<Value> &a) override
        {
            if (n == "cabecalho" || n == "header") {
                NativeValidation::count(a.size(), 1, 1, n);
                const auto key=text(a[0],"header");
                return headers.objeto->existe(key)?headers.objeto->obter(key):Value::null();
            }
            NativeValidation::count(a.size(), 0, 0, n);
            if(n=="exigirSucesso"||n=="raiseForStatus") {
                if(response.status<200||response.status>=300)
                    fail("ApiStatusError","Servidor retornou HTTP "+std::to_string(response.status)+".",response.url,method,response.status);
                return data;
            }
            if (n == "json")
                return parse();
            if (n == "txt")
            {
                if (!jls::utf8::valid(response.corpo))
                    fail("ApiBodyError", "Corpo nao e texto UTF-8.");
                return Value::fromString(response.corpo);
            }
            if (n == "bytes")
                return Value::fromBytes(std::vector<std::uint8_t>(response.corpo.begin(), response.corpo.end()));
            return NativeObject::executarMetodo(n, a);
        }
    };
    class ApiRequest final : public AsyncValue
    {
        std::string url, method;
        std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now();
        long long elapsed = -1;
        int statusCode = 0;

    public:
        ApiRequest(const std::shared_ptr<AsyncContext> &c, std::string u, std::string m) : AsyncValue(c, "ApiRequest"), url(std::move(u)), method(std::move(m)) {}
        std::string paraJson() const override { fail("ApiBodyError", "ApiRequest nao e JSON; aguarde a resposta e use res.dados."); }
        void finished(long long = -1, int status = 0)
        {
            if (elapsed >= 0) return;
            elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count();
            statusCode = status;
        }
        bool possuiPropriedade(const std::string &n) const override
        {
            return ApiContract::contains("ApiRequest", n, "property") || AsyncValue::possuiPropriedade(n);
        }
        Value obterPropriedade(const std::string &n) const override
        {
            if (n == "url")
                return Value::fromString(url);
            if (n == "metodo" || n == "method")
                return Value::fromString(method);
            if (n == "status")
                return Value::fromNumber(statusCode);
            if (n == "tempo" || n == "time")
                return Value::fromNumber(static_cast<double>(elapsed >= 0 ? elapsed : std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count()));
            return AsyncValue::obterPropriedade(n);
        }
    };
    Value start(const std::shared_ptr<AsyncContext> &ctx, std::string url, std::string method, Config cfg, const Value &body, bool hasBody)
    {
        method = upper(method);
        if (method != "GET" && method != "POST" && method != "PUT" && method != "PATCH" && method != "DELETE" && method != "HEAD")
            fail("ApiBodyError", "Metodo HTTP nao suportado.", url, method);
        url = withQuery(url, cfg);
        std::string payload;
        if (hasBody)
        {
            if (body.tipo == ValueType::STRING)
                payload = body.texto;
            else if (body.tipo == ValueType::BYTES)
                payload.assign(body.bytes->data().begin(), body.bytes->data().end());
            else
            {
                try
                {
                    jsonBody(body);
                    payload = jsonStringificar(body);
                }
                catch (const std::exception &)
                {
                    fail("ApiBodyError", "Corpo nao pode ser serializado como JSON.", url, method);
                }
                if (!cfg.headers.count("content-type"))
                    cfg.headers["content-type"] = "application/json";
                if (!cfg.headers.count("accept"))
                    cfg.headers["accept"] = "application/json";
            }
        }
        if (payload.size() > cfg.transport.maxRequestBytes)
            fail("ApiBodyError", "Corpo excede o limite da requisicao.", url, method);
        auto req = std::make_shared<ApiRequest>(ctx, url, method);
        ctx->track(req);
        auto cancelled = std::make_shared<std::atomic<bool>>(false);
        cfg.transport.cancelamento = cancelled;
        ErrorInfo reason;
        reason.type = "ApiCancelError";
        reason.message = "Requisicao cancelada.";
        reason.url = safeUrl(url);
        reason.method = method;
        reason.cancelled = true;
        reason.code = JLErrorCode::HTTP;
        std::weak_ptr<ApiRequest> cancellationTarget = req;
        req->onCancel([cancelled, cancellationTarget]
                      { *cancelled = true; if (auto target = cancellationTarget.lock()) target->finished(); }, errorValue(reason));
        std::vector<std::pair<std::string, std::string>> headers(cfg.headers.begin(), cfg.headers.end());
        std::weak_ptr<AsyncContext> weak = ctx;
        std::weak_ptr<ApiRequest> request = req;
        try
        {
            ctx->background([weak, request, url, method, headers = std::move(headers), payload = std::move(payload), options = cfg.transport]()
                            {
            auto raw=std::make_shared<HttpResposta>();
            try{*raw=HttpClient::solicitar(method,url,headers,payload,options);}
            catch(const std::exception &){raw->falha=HttpFalha::Conexao;raw->erro="Falha interna do transporte HTTP.";}
            if(auto context=weak.lock())context->post([request,raw,url,method]
            {
                auto target=request.lock();if(!target||!target->pending())return;
                target->finished(raw->tempoMs,raw->status);
                if(!raw->sucesso())
                {
                    ErrorInfo info;info.type=raw->falha==HttpFalha::Url?"ApiUrlError":raw->falha==HttpFalha::Dns?"ApiDnsError":raw->falha==HttpFalha::Tls?"ApiTlsError":raw->falha==HttpFalha::Timeout?"ApiTimeoutError":raw->falha==HttpFalha::Cancelada?"ApiCancelError":raw->falha==HttpFalha::Corpo?"ApiBodyError":raw->falha==HttpFalha::Cabecalho?"ApiHeaderError":"ApiConnectionError";
                    info.message=raw->erro;info.url=safeUrl(url);info.method=method;info.status=raw->status;info.timeout=raw->falha==HttpFalha::Timeout;info.cancelled=raw->falha==HttpFalha::Cancelada;info.code=JLErrorCode::HTTP;
                    target->reject(errorValue(std::move(info)),raw->falha==HttpFalha::Cancelada);return;
                }
                try{target->resolve(Value::fromNative(std::make_shared<ApiResponse>(std::move(*raw),method)));}
                catch(const ValueError &e){target->reject(e.detail);}
                catch(const std::exception &){target->reject(errorValue("ApiBodyError","Nao foi possivel converter a resposta HTTP."));}
            }); });
        }
        catch (const ValueError &e)
        {
            req->reject(e.detail);
        }
        return Value::fromNative(req);
    }
    class ApiClient final : public NativeObject
    {
        std::shared_ptr<AsyncContext> ctx;
        std::string base;
        Config defaults;

    public:
        ApiClient(std::shared_ptr<AsyncContext> c, std::string url) : NativeObject("ApiClient"), ctx(std::move(c)), base(std::move(url)) { validUrl(base); }
        std::string representar() const override { return "<ApiClient>"; }
        std::string paraJson() const override { fail("ApiBodyError", "ApiClient nao pode ser serializado como JSON."); }
        bool possuiPropriedade(const std::string &n) const override { return ApiContract::contains("ApiClient", n, "property"); }
        Value obterPropriedade(const std::string &n) const override { return n == "url" ? Value::fromString(base) : NativeObject::obterPropriedade(n); }
        bool possuiMetodo(const std::string &n) const override { return ApiContract::contains("ApiClient", n, "method"); }
        Value executarMetodo(const std::string &n, const std::vector<Value> &args) override
        {
            if (n == "cfg")
            {
                NativeValidation::count(args.size(), 1, 1, n);
                auto next = defaults;
                configure(next, args[0]);
                defaults = std::move(next);
                return Value::null();
            }
            Config cfg = defaults;
            std::string url = base, method = upper(n);
            Value body;
            bool hasBody = false;
            if (n == "req")
            {
                NativeValidation::count(args.size(), 1, 1, n);
                configure(cfg, args[0], true);
                auto *o = args[0].objeto;
                if (o->existe("url"))
                    url = join(base, text(o->obter("url"), "url"));
                method = o->existe("method") ? text(o->obter("method"), "method") : o->existe("metodo") ? text(o->obter("metodo"), "metodo")
                                                                                                        : "GET";
                if (o->existe("body") || o->existe("corpo"))
                {
                    body = o->obter(o->existe("body") ? "body" : "corpo");
                    hasBody = true;
                }
            }
            else if (n == "get" || n == "delete" || n == "head")
            {
                NativeValidation::count(args.size(), 0, 2, n);
                std::size_t i = 0;
                if (!args.empty() && args[0].tipo == ValueType::STRING)
                {
                    url = join(base, args[0].texto);
                    i = 1;
                }
                if (i < args.size())
                    configure(cfg, args[i++]);
                if (i != args.size())
                    fail("ApiBodyError", "Argumentos ambiguos no cliente HTTP.");
            }
            else if (n == "post" || n == "put" || n == "patch")
            {
                NativeValidation::count(args.size(), 1, 3, n);
                std::size_t i = 0;
                if (args.size() >= 2 && args[0].tipo == ValueType::STRING)
                {
                    url = join(base, args[0].texto);
                    i = 1;
                }
                body = args[i++];
                hasBody = true;
                if (i < args.size())
                    configure(cfg, args[i++]);
                else if (body.tipo == ValueType::OBJECT && (body.objeto->existe("body") || body.objeto->existe("corpo")))
                {
                    configure(cfg, body, true);
                    body = body.objeto->obter(body.objeto->existe("body") ? "body" : "corpo");
                }
                if (i != args.size())
                    fail("ApiBodyError", "Argumentos ambiguos no cliente HTTP.");
            }
            else
                return NativeObject::executarMetodo(n, args);
            return start(ctx, url, method, std::move(cfg), body, hasBody);
        }
    };
}
void NativeApi::registrar(Module &module, const std::shared_ptr<AsyncContext> &context)
{
    module.definirNativo("__call", [context](const std::vector<Value> &args)
                         {NativeValidation::count(args.size(),1,1,"api");return Value::fromNative(std::make_shared<ApiClient>(context,text(args[0],"url"))); });
    for (const std::string method : {"get", "head", "post", "put", "patch", "delete", "req"})
        module.definirNativo(method, [context, method](const std::vector<Value> &args)
                             {
            if(method=="req")
            {
                NativeValidation::count(args.size(),1,1,"api.req");
                if(args[0].tipo!=ValueType::OBJECT||!args[0].objeto->existe("url"))fail("ApiUrlError","api.req exige url.");
                ApiClient client(context,text(args[0].objeto->obter("url"),"url"));return client.executarMetodo(method,args);
            }
            const bool sendsBody=method=="post"||method=="put"||method=="patch";
            NativeValidation::count(args.size(),sendsBody?2:1,sendsBody?3:2,"api."+method);
            ApiClient client(context,text(args[0],"url"));
            if(sendsBody&&args.size()==3)
                return client.executarMetodo(method,{Value::fromString(""),args[1],args[2]});
            return client.executarMetodo(method,std::vector<Value>(args.begin()+1,args.end())); });
}
