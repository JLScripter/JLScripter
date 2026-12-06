#include "std/whatsapp/whatsapp_local.hpp"
#include "std/whatsapp/whatsapp_link.hpp"
#include "std/common/module_utils.hpp"
#include "std/json/json_parser.hpp"
#include "std/json/json_format.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/byte_buffer.hpp"
#include "runtime/core/function.hpp"
#include "runtime/core/object.hpp"
#include "runtime/core/error_value.hpp"
#include "runtime/files/file_service.hpp"
#include "runtime/time/time_runtime.hpp"
#include "network/http/client/http_client.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <random>
#include <regex>
#include <sstream>

namespace {
    struct Method {
        const char * kind,
        * pt,
        * en,
        * rpc,
        * args,
        * parameters,
        * result,
        * doc;
    };
    constexpr Method methods[] = {
        #define WA_METHOD(kind,pt,en,rpc,args,parameters,result,doc) {#kind,#pt,#en,#rpc,args,parameters,result,doc},
        #define WA_PROPERTY(kind,pt,en,type)
        #define WA_TYPE(kind,type)
        #include "std/whatsapp/whatsapp_methods.def"
        #undef WA_TYPE
        #undef WA_PROPERTY
        #undef WA_METHOD
    };
    const char * nativeType(const std::string & kind) {
        #define WA_TYPE(name,type) if (kind == #name) return #type;
        #define WA_METHOD(...)
        #define WA_PROPERTY(...)
        #include "std/whatsapp/whatsapp_methods.def"
        #undef WA_PROPERTY
        #undef WA_METHOD
        #undef WA_TYPE
        throw std::logic_error("WhatsApp: tipo nativo desconhecido.");
    }
    const Method * find(const std::string & kind, const std::string & name) {
        for (const auto & m: methods) if (kind == m.kind &&(name == m.pt || name == m.en)) return & m;
        return nullptr;
    }
    Value field(const Value & object, const std::string & name, Value fallback = Value::null()) {
        return object.tipo == ValueType::OBJECT && object.objeto->existe(name)?object.objeto->obter(name): fallback;
    }
    std::string env(const char * name, const std::string & fallback = "") {
        const char * value = std::getenv(name);
        return value?value: fallback;
    }
    struct State: std::enable_shared_from_this < State > {
        std::weak_ptr < AsyncContext > context;
        TimeRuntime * time = nullptr;
        std::string url,
        token,
        session,
        status = "criado";
        std::string subscriber;
        double cursor = 0;
        bool polling = false;
        bool stopped = false;
        bool connecting = false;
        std::uint64_t eventGeneration = 0;
        std::shared_ptr < std::atomic < bool >> cancelled = std::make_shared < std::atomic < bool >>(false);
        std::shared_ptr < TimerHandle > timer;
        std::unordered_map < std::string,
        AsyncCallback > handlers;
        ~State() {
            * cancelled = true;
            if (timer) timer->cancelar();
        }
        void poll();
        void startEvents() {
            if (timer && timer->ativo()) return;
            stopped = false;
            cursor = 0;
            std::random_device random;
            subscriber = std::to_string(random()) + "-" + std::to_string(random());
            cancelled = std::make_shared < std::atomic < bool >>(false);
            ++eventGeneration;
            std::weak_ptr < State > weak = shared_from_this();
            timer = time->cada(100, [weak] {
                if (auto state = weak.lock()) state->poll();
                });
        }
        void stopEvents() {
            stopped = true;
            polling = false;
            * cancelled = true;
            ++eventGeneration;
            if (timer) timer->cancelar();
        }
        void deliver(const Value & event);
        void event(const std::string & type, const Value & value);
    };
    class Remote final: public NativeObject {
        std::shared_ptr < State > state;
        std::string kind;
        Value data;
        public:
        Remote(std::shared_ptr < State > state, std::string kind,
            Value data): NativeObject(nativeType(kind)),
        state(std::move(state)),
        kind(std::move(kind)),
        data(std::move(data)) {
    }
    std::shared_ptr < State > sharedState() const {
        return state;
    }
    bool possuiPropriedade(const std::string & name) const override {
        return data.tipo == ValueType::OBJECT && data.objeto->existe(name);
    }
    Value obterPropriedade(const std::string & name) const override {
        if (possuiPropriedade(name)) return data.objeto->obter(name);
        return NativeObject::obterPropriedade(name);
    }
    bool possuiMetodo(const std::string & name) const override {
        return find(kind, name) != nullptr;
    }
    Value executarMetodo(const std::string & name, const std::vector < Value > & args) override;
};
Value wrap(const Value & value, const std::shared_ptr < State > & state) {
    if (value.tipo == ValueType::LISTA) {
        auto list = std::make_shared < List >();
        for (const auto & item: value.lista->valores) list->adicionar(wrap(item, state));
        return Value::fromOwnedLista(list);
    }
    const auto kind = field(value, "kind");
    if (kind.tipo != ValueType::STRING) return value;
    const auto data = field(value, "data");
    if (kind.texto == "message" || kind.texto == "contact" || kind.texto == "group") return Value::fromNative(std::make_shared < Remote >(state,
        

        kind.texto, data));
    if (kind.texto == "bytes") {
        constexpr std::size_t mediaLimit = 8 * 1024 * 1024;
        if (data.tipo != ValueType::STRING || data.texto.size() > 4 *((mediaLimit + 2) / 3))
        throw std::runtime_error("WhatsAppBridgeError: buffer invalido ou excede 8 MiB.");
        auto bytes = ByteBuffer::decodeBase64(data.texto);
        if (bytes.size() > mediaLimit) throw std::runtime_error("WhatsAppBridgeError: midia excede 8 MiB.");
        return Value::fromBytes(std::move(bytes));
    }
    throw std::runtime_error("WhatsAppBridgeError: tipo de resposta desconhecido.");
}
Value response(const HttpResposta & raw, Value * rejected = nullptr) {
    if (!raw.sucesso()) throw std::runtime_error("WhatsAppBridgeError: " + raw.erro);
    const auto value = jsonParsear(raw.corpo);
    if (raw.status < 200 || raw.status >= 300) {
        if (rejected) * rejected = value;
        const auto message = field(value, "erro",
            Value::fromString("HTTP " + std::to_string(raw.status)));
        throw std::runtime_error(message.toString());
    }
    return value;
}
void State::deliver(const Value & entry) {
    const auto id = field(entry, "id");
    if (id.tipo != ValueType::NUMBER || id.numero <= cursor) return;
    cursor = id.numero;
    event(field(entry, "type").texto, field(entry, "value"));
}
void State::event(const std::string & type, const Value & value) {
    const auto found = handlers.find(type);
    if (found == handlers.end()) return;
    // Copy before invocation: callbacks may register another handler or stop.
    const auto callback = found->second;
    const auto result = callback({
        wrap(value, shared_from_this())
        });
    if (result.tipo == ValueType::NATIVE_OBJECT) if (auto pending = std::dynamic_pointer_cast < AsyncValue >(result.nativo)) if (auto ctx = context.lock()) ctx->await (pending);
}
void State::poll() {
    if (polling || stopped) return;
    auto ctx = context.lock();
    if (!ctx) return;
    polling = true;
    const auto generation = eventGeneration;
    const auto address = url + "/v2/events?session=" + session + "&cursor=" + std::to_string(static_cast < long long >(cursor)) + "&subscriber=" + subscriber;
    const auto bearer = token;
    const auto cancel = cancelled;
    const std::weak_ptr < State > weak = shared_from_this();
    const auto owner = context;
    try {
        ctx->background([weak, owner, address, bearer, cancel, generation] {
            HttpOpcoes options;
                options.timeoutMs = 2000;
                options.redirects = false;
                options.maxResponseBytes = 4 * 1024 * 1024;
                options.cancelamento = cancel;
                auto raw = HttpClient::solicitar("GET", address, {
                    {
                        "Authorization",
                        "Bearer " + bearer
                        }
                    }, "", options);
                if (auto context = owner.lock()) context->post([
                    weak,
                    raw = std::move(raw),
                    generation
                ] {
                    auto state = weak.lock();
                        if (!state || state->eventGeneration != generation) return;
                        struct ResetPolling {
                            State & state;
                            std::uint64_t generation;
                            ~ResetPolling() {
                                if (state.eventGeneration == generation) state.polling = false;
                            }
                        }
                        reset {
                            * state,
                            generation
                        };
                        Value batch;
                        try {
                            batch = response(raw);
                        }
                        catch (const std::exception & error) {
                            state->status = "erro";
                            state->stopEvents();
                            if (state->handlers.count("error")) state->event("error",
                                Value::fromString(error.what()));
                            else if (!state->connecting) throw;
                            return;
                        }
                        state->status = field(batch, "state",
                            Value::fromString(state->status)).texto;
                        const auto events = field(batch, "events");
                        if (events.tipo != ValueType::LISTA) throw std::runtime_error("WhatsAppBridgeError: lote de eventos invalido.");
                        for (const auto & entry: events.lista->valores) {
                            if (state->eventGeneration != generation) return;
                            state->deliver(entry);
                        }
                        state->cursor = std::max(state->cursor, field(batch, "cursor",
                            Value::fromNumber(state->cursor)).numero);
                        if (!state->connecting &&(state->status == "desconectado" || state->status == "falha_autenticacao" || state->status == "erro"))
                        state->stopEvents();
                    });
            });
    } catch (...) {
        polling = false;
        throw;
    }
}
Value rpc(const std::shared_ptr < State > & state, const std::string & target,
    const std::string & id, const std::string & method, const std::vector < Value > & args) {
    auto ctx = state->context.lock();
    if (!ctx) throw std::runtime_error("WhatsAppContextError: runtime encerrado.");
    auto request = std::make_shared < Object >();
    request->definir("session", Value::fromString(state->session));
    if (!state->subscriber.empty()) request->definir("subscriber",
        Value::fromString(state->subscriber));
    request->definir("target", Value::fromString(target));
    request->definir("id", Value::fromString(id));
    request->definir("method", Value::fromString(method));
    auto values = std::make_shared < List >();
    values->valores = args;
    request->definir("args", Value::fromOwnedLista(values));
    const auto body = JsonFormat::stringify(Value::fromOwnedObject(request));
    auto pending = ctx->create();
    const auto address = state->url + "/v2/rpc";
    const auto token = state->token;
    const bool opens = method == "connect" || method == "restart";
    const auto cancel = std::make_shared < std::atomic < bool >>(false);
    pending->onCancel([cancel, state, opens] {
        * cancel = true;
            if (opens) {
                state->connecting = false;
                state->stopEvents();
            }
        });
    const std::weak_ptr < State > weak = state;
    const auto owner = state->context;
    try {
        ctx->background([owner, weak, pending, address, token, body, cancel, method, opens] {
            HttpOpcoes options;
                options.redirects = false;
                options.timeoutMs = opens?125000: 30000;
                options.cancelamento = cancel;
                options.maxResponseBytes = 12 * 1024 * 1024;
                auto raw = HttpClient::solicitar("POST", address, {
                    {
                        "Authorization",
                        "Bearer " + token
                        },
                        {
                            "Content-Type",
                            "application/json"
                        }
                    }, body, options);
                if (auto context = owner.lock()) context->post([
                    weak,
                    pending,
                    raw = std::move(raw),
                    method,
                    opens
                ] {
                    if (!pending->pending()) return;
                        auto state = weak.lock();
                        if (!state) {
                            pending->reject(errorValue("WhatsAppClientError",
                                "Cliente encerrado antes da resposta."));
                            return;
                        }
                        Value rejected;
                        try {
                            auto result = wrap(response(raw, & rejected), state);
                            if (opens || method == "stop") {
                                if (result.tipo != ValueType::BOOLEAN ||!result.booleano)
                                throw std::runtime_error("Resposta de sessao invalida na ponte WhatsApp.");
                                state->connecting = false;
                                state->status = opens?"conectado": "desconectado";
                                if (!opens) state->stopEvents();
                            }
                            if (method == "showQr") {
                                if (result.tipo != ValueType::STRING) throw std::runtime_error("Ponte nao devolveu um QR renderizado.");
                                std::cout << result.texto << '\n' << std::flush;
                                result = Value::fromBoolean(true);
                            }
                            pending->resolve(result);
                        } catch (const std::exception & error) {
                            if (opens) {
                                state->connecting = false;
                                state->status = field(rejected, "state",
                                    Value::fromString("erro")).texto;
                                state->stopEvents();
                                try {
                                    state->deliver(field(rejected, "event"));
                                }
                                catch (const std::exception & callbackError) {
                                    pending->reject(errorValue("WhatsAppCallbackError",
                                        callbackError.what()));
                                    return;
                                }
                            }
                            pending->reject(errorValue("WhatsAppBridgeError", error.what()));
                        }
                    });
            });
    } catch (const std::exception & error) {
        if (opens) {
            state->connecting = false;
            state->stopEvents();
        }
        pending->reject(errorValue("WhatsAppQueueError", error.what()));
    }
    return Value::fromNative(pending);
}
void validate(const Method & method, const std::vector < Value > & args) {
    const auto count = std::char_traits < char >::length(method.args);
    const auto operation = std::string("whatsapp.") + method.pt;
    ModuleUtils::quantidade(args, count, count, operation);
    std::istringstream names(method.parameters);
    for (std::size_t i = 0; i < count; ++i) {
        std::string name;
        std::getline(names, name, ',');
        ValueType expected;
        switch (method.args[i]) {
            case 's': expected = ValueType::STRING;
            break;
            case 'f': expected = ValueType::FUNCTION;
            break;
            case 'n': expected = ValueType::NUMBER;
            break;
            case 'o': expected = ValueType::OBJECT;
            break;
            default: expected = ValueType::LISTA;
            break;
        }
        NativeValidation::parameter(args[i], ParameterSpec(name, {
            expected
            }), operation);
        if (expected == ValueType::NUMBER &&!std::isfinite(args[i].numero))
        throw std::runtime_error("WhatsAppArgumentError: " + name + " deve ser finito.");
    }
}
Value Remote::executarMetodo(const std::string & name, const std::vector < Value > & arguments) {
    const auto * method = find(kind, name);
    if (!method) return NativeObject::executarMetodo(name, arguments);
    validate(* method, arguments);
    auto args = arguments;
    const std::string operation = method->rpc;
    if (kind == "client") {
        if (operation == "connected") return Value::fromBoolean(state->status == "conectado");
        if (operation == "state") return Value::fromString(state->status);
        if (method->args[0] == 'f') {
            auto ctx = state->context.lock();
            if (!ctx) throw std::runtime_error("WhatsAppContextError: runtime encerrado.");
            const auto count = args[0].funcao->getParametros().size();
            if (count > 1) throw std::runtime_error("WhatsAppCallbackError: evento aceita callback com zero ou um parametro.");
            const auto callback = ctx->callbackFactory(args[0].funcao);
            state->handlers[operation] = [callback, count](const std::vector < Value > & values) {
                return callback(count?values: std::vector < Value > {
                });
        };
        return Value::null();
    }
    if (operation == "connect" || operation == "restart") {
        state->status = "conectando";
        state->connecting = true;
        state->startEvents();
    }
    if (!args.empty() && operation != "group" && operation != "createGroup") args[0] = Value::fromString(WhatsAppLink::normalizeNumber(args[0].texto));
    if (operation == "createGroup") for (const auto & participant: args[1].lista->valores) {
        if (participant.tipo != ValueType::STRING) throw std::runtime_error("WhatsAppArgumentError: participante deve ser String.");
        WhatsAppLink::normalizeNumber(participant.texto);
    }
    if (operation == "sendImage" || operation == "sendVideo" || operation == "sendAudio" || operation == "sendFile") {
        auto files = jls::files::FileService::local();
        files.regular(files.path(args[1].texto), "whatsapp.enviarMidia");
        args[1] = Value::fromString(files.path(args[1].texto).u8string());
    }
    if (operation == "sendLocation" &&(std::abs(args[1].numero) > 90 || std::abs(args[2].numero) > 180)) throw std::runtime_error("WhatsAppArgumentError: latitude/longitude fora do intervalo.");
} else if ((kind == "group" && operation != "sendMessage" &&!args.empty()) ||(kind == "message" && operation == "forward")) args[0] = Value::fromString(WhatsAppLink::normalizeNumber(args[0].texto));
return rpc(state, kind, field(data, "id", Value::fromString("")).texto, operation, args);
}
Value client(const std::vector < Value > & args, std::shared_ptr < AsyncContext > context,
    TimeRuntime * time) {
    if (!context ||!time) throw std::runtime_error("WhatsAppContextError: cliente local exige contexto assincrono do runtime.");
    auto state = std::make_shared < State >();
    state->context = context;
    state->time = time;
    const auto config = args[0];
    const std::vector < std::string > allowed = {
        "autenticacao",
        "authentication",
        "sessao",
        "session",
        "url",
        "token"
    };
    for (const auto & item: config.objeto->itens()) if (std::find(allowed.begin(), allowed.end(),
        item.first) == allowed.end()) throw std::runtime_error("WhatsAppConfigError: campo desconhecido: " + item.first);
    const auto get = [&](const char * pt, const char * en, const std::string & fallback) {
        auto value = field(config, pt, field(config, en, Value::fromString(fallback)));
        if (value.tipo != ValueType::STRING) throw std::runtime_error(std::string("WhatsAppConfigError: campo deve ser String: ") + pt);
        return value.texto;
    };
    if (get("autenticacao", "authentication",
        "local") != "local") throw std::runtime_error("WhatsAppConfigError: cliente() usa autenticacao local; Cloud API continua em criar().");
    state->session = get("sessao", "session", "padrao");
    if (!std::regex_match(state->session,
        std::regex("[A-Za-z0-9_-]{1,64}"))) throw std::runtime_error("WhatsAppConfigError: sessao deve conter 1 a 64 letras, digitos, _ ou -.");
    state->url = get("url", "url", env("JLS_WHATSAPP_URL", "http://127.0.0.1:3211"));
    std::string scheme,
    host,
    port,
    path;
    if (!HttpClient::separarUrl(state->url, scheme, host, port,
        path) || scheme != "http" || host != "127.0.0.1" ||(path != "/" &&!path.empty())) throw std::runtime_error("WhatsAppConfigError: ponte local deve usar http://127.0.0.1:porta sem caminho.");
    if (state->url.back() == '/') state->url.pop_back();
    state->token = get("token", "token", env("JLS_WHATSAPP_TOKEN"));
    if (state->token.size() < 24 || state->token.find_first_of("\r\n") != std::string::npos) throw std::runtime_error("WhatsAppConfigError: defina JLS_WHATSAPP_TOKEN com pelo menos 24 caracteres; mesmo token da ponte.");
    return Value::fromNative(std::make_shared < Remote >(state, "client", Value::null()));
}
}
void WhatsAppLocal::registerMethods(Module & module, std::shared_ptr < AsyncContext > context,
    TimeRuntime * time) {
    FunctionSpec create;
    create.name = "cliente";
    create.aliases = {
        "client"
    };
    create.parameters = {
        ParameterSpec("config", {
            ValueType::OBJECT
            })
    };
    create.returns.types = {
        ValueType::NATIVE_OBJECT
    };
    create.documentation = "Cliente WhatsApp local autenticado por ponte Baileys; eventos e operacoes awaitable.";
    module.definirNativo(std::move(create), [context, time](const std::vector < Value > & args) {
        return client(args, context, time);
        });
    FunctionSpec normalize;
    normalize.name = "normalizarNumero";
    normalize.aliases = {
        "normalizeNumber"
    };
    normalize.parameters = {
        ParameterSpec("numero", {
            ValueType::STRING
            })
    };
    normalize.returns.types = {
        ValueType::STRING
    };
    module.definirNativo(normalize, [](const std::vector < Value > & args) {
        return Value::fromString(WhatsAppLink::normalizeNumber(args[0].texto));
        });
    FunctionSpec valid;
    valid.name = "numeroValido";
    valid.aliases = {
        "isValidNumber"
    };
    valid.returns.types = {
        ValueType::BOOLEAN
    };
    valid.parameters = {
        ParameterSpec("numero", {
            ValueType::STRING
            })
    };
    module.definirNativo(std::move(valid), [](const std::vector < Value > & args) {
        try {
            WhatsAppLink::normalizeNumber(args[0].texto); return Value::fromBoolean(true);
            } catch (const JLRuntimeError &) {
                return Value::fromBoolean(false);
            }
        });
    FunctionSpec qr;
    qr.name = "mostrarQr";
    qr.aliases = {
        "showQr"
    };
    qr.parameters = {
        ParameterSpec("codigo", {
            ValueType::STRING
            })
    };
    qr.returns.types = {
        ValueType::NATIVE_OBJECT
    };
    module.definirNativo(qr, [context, time](const std::vector < Value > & args) {
        auto config = Value::fromOwnedObject(std::make_shared < Object >());
            auto value = client({
                config
                }, context, time);
            auto remote = std::dynamic_pointer_cast < Remote >(value.nativo);
            return rpc(remote->sharedState(), "root", "", "showQr", args);
        });
}
