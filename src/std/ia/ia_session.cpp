#include "std/ia/ia_session.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include "std/common/module_utils.hpp"
#include <algorithm>
#include <cmath>

namespace {
enum class Operation {
#define IA_METHOD(id, ...) id,
#include "std/ia/ia_methods.def"
#undef IA_METHOD
};
struct Method {Operation op; const char *pt, *en; unsigned min, max;};
constexpr Method methods[] = {
#define IA_METHOD(id, pt, en, min, max, ...) {Operation::id, pt, en, min, max},
#include "std/ia/ia_methods.def"
#undef IA_METHOD
};
const Method *findMethod(const std::string &name) {
    for (const auto &method : methods)
        if (name == method.pt || name == method.en) return &method;
    return nullptr;
}
Value object() { return Value::fromOwnedObject(std::make_shared<Object>()); }
Value message(const std::string &role, const std::string &text) {
    auto row = object();
    row.objeto->definir("role", Value::fromString(role));
    row.objeto->definir("content", Value::fromString(text));
    return row;
}
Value field(const Value &object, const std::string &name, ValueType type) {
    if (object.tipo == ValueType::OBJECT && object.objeto->existe(name)) {
        auto value = object.objeto->obter(name);
        if (value.tipo == type) return value;
    }
    throw std::runtime_error("IaResponseError: campo ausente ou invalido: " + name);
}
double number(const Value &value, const std::string &name, double min, double max, bool integral=true) {
    if (value.tipo != ValueType::NUMBER || !std::isfinite(value.numero) || value.numero < min ||
        value.numero > max || (integral && std::floor(value.numero) != value.numero))
        throw std::runtime_error("IaConfigError: valor fora do intervalo para " + name);
    return value.numero;
}
std::string boundedText(const std::vector<Value> &args, const std::string &name) {
    auto text = ModuleUtils::texto(args, 0, name);
    if (text.size() > 64 * 1024) throw std::runtime_error("IaLimitError: texto excede 64 KiB.");
    return text;
}
}

IaSession::IaSession(const Value &options) : NativeObject("IaSession") {
    if (options.tipo != ValueType::OBJECT) throw std::runtime_error("IaConfigError: ia.criar exige um objeto.");
    for (const auto &[name, value] : options.objeto->itens()) {
        if (name == "modelo" || name == "model") {
            if (value.tipo == ValueType::NATIVE_OBJECT) provider = std::dynamic_pointer_cast<IaModel>(value.nativo);
        } else if (name == "temperatura" || name == "temperature") temperature = number(value,name,0,2,false);
        else if (name == "contexto" || name == "context") context = static_cast<int>(number(value,name,128,32768));
        else if (name == "threads") threads = static_cast<int>(number(value,name,1,64));
        else if (name == "maxTokens") maxTokens = static_cast<int>(number(value,name,1,8192));
        else if (name == "nome" || name == "name") {
            if (value.tipo != ValueType::STRING) throw std::runtime_error("IaConfigError: nome exige texto.");
        } else throw std::runtime_error("IaConfigError: opcao desconhecida: " + name);
    }
    if (!provider) throw std::runtime_error("IaModelError: informe modelo criado por ia.gguf, ia.ollama ou ia.api.");
}

Value IaSession::messages(bool includeSystem) const {
    auto rows = std::make_shared<List>();
    if (includeSystem && !instruction.empty()) rows->adicionar(message("system", instruction));
    for (const auto &[role, text] : history) rows->adicionar(message(role, text));
    return Value::fromOwnedLista(rows);
}

Value IaSession::generate(const std::string &prompt, bool regenerate) {
    if (regenerate && history.size() < 2) throw std::runtime_error("IaHistoryError: historico vazio.");
    if (!regenerate && (prompt.empty() || history.size() >= 128))
        throw std::runtime_error("IaLimitError: mensagem vazia ou limite de 64 turnos atingido.");
    auto rows = messages(true);
    if (regenerate) rows.lista->remover();
    else rows.lista->adicionar(message("user", prompt));
    auto request = object();
    request.objeto->definir("messages", rows);
    request.objeto->definir("model", Value::fromString(provider->name()));
    request.objeto->definir("stream", Value::fromBoolean(false));
    const bool ollama = provider->backend() == IaModel::Backend::Ollama;
    auto params = ollama ? object() : request;
    params.objeto->definir("temperature", Value::fromNumber(temperature));
    params.objeto->definir(ollama ? "num_predict" : "max_tokens", Value::fromNumber(maxTokens));
    if (ollama) {
        params.objeto->definir("num_ctx", Value::fromNumber(context));
        params.objeto->definir("num_thread", Value::fromNumber(threads));
        request.objeto->definir("options", params);
    }
    provider->load(context, threads);
    auto response = provider->request(ollama ? "/api/chat" : "/v1/chat/completions", request);
    if (!ollama) {
        const auto choices = field(response, "choices", ValueType::LISTA);
        if (choices.lista->valores.empty()) throw std::runtime_error("IaResponseError: nenhuma resposta do modelo.");
        response = choices.lista->valores.front();
    }
    const auto reply = field(field(response,"message",ValueType::OBJECT), "content", ValueType::STRING);
    if (reply.texto.empty() || reply.texto.size() > 256*1024)
        throw std::runtime_error("IaResponseError: resposta vazia ou superior a 256 KiB.");
    if (regenerate) history.back().second = reply.texto;
    else {
        history.reserve(history.size()+2);
        history.emplace_back("user",prompt);
        history.emplace_back("assistant",reply.texto);
    }
    return reply;
}

bool IaSession::possuiMetodo(const std::string &name) const { return findMethod(name) != nullptr; }
Value IaSession::executarMetodo(const std::string &name, const std::vector<Value> &args) {
    const auto method = findMethod(name);
    if (!method) return NativeObject::executarMetodo(name, args);
    ModuleUtils::quantidade(args, method->min, method->max, name);
    switch (method->op) {
    case Operation::ask: case Operation::generate: case Operation::chat: return generate(boundedText(args,name),false);
    case Operation::regenerate: return generate("",true);
    case Operation::system: instruction = boundedText(args,name); break;
    case Operation::history: return messages(false);
    case Operation::clear: history.clear(); break;
    case Operation::temperature: temperature=number(args[0],name,0,2,false); break;
    case Operation::tokens: maxTokens=static_cast<int>(number(args[0],name,1,8192)); break;
    case Operation::load: case Operation::unload:
        if (provider->backend()!=IaModel::Backend::Gguf)
            throw std::runtime_error("IaBackendError: o ciclo de vida do modelo remoto pertence ao provedor.");
        if (method->op==Operation::load) provider->load(context,threads);
        else provider->unload();
        break;
    case Operation::tokenize: case Operation::count: case Operation::detokenize: {
        if (provider->backend()!=IaModel::Backend::Gguf)
            throw std::runtime_error("IaCapabilityError: tokenizador exige o backend GGUF.");
        const bool decode=method->op==Operation::detokenize;
        auto body=object();
        if (decode) {
            if (args[0].tipo!=ValueType::LISTA || args[0].lista->valores.size()>65536)
                throw std::runtime_error("IaTokenError: lista de ate 65536 IDs esperada.");
            for (const auto &id:args[0].lista->valores) number(id,"token",0,2147483647);
            body.objeto->definir("tokens",args[0]);
        } else body.objeto->definir("content",Value::fromString(boundedText(args,name)));
        provider->load(context,threads);
        const auto result=provider->request(decode?"/detokenize":"/tokenize",body);
        if (decode) return field(result,"content",ValueType::STRING);
        const auto ids=field(result,"tokens",ValueType::LISTA);
        return method->op==Operation::count ? Value::fromNumber(ids.lista->tamanho()) : ids;
    }
    }
    return Value::null();
}
