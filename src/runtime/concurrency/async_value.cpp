#include "runtime/concurrency/async_value.hpp"
#include "runtime/core/error_value.hpp"
#include "runtime/core/function_spec.hpp"
#include "runtime/time/time_runtime.hpp"
#include <algorithm>
#include <chrono>

AsyncContext::AsyncContext() : owner(std::this_thread::get_id()) {}
AsyncContext::~AsyncContext() { shutdown(); }
void AsyncContext::requireOwner() const
{
    if (!alive || owner != std::this_thread::get_id())
        throw ValueError(errorValue("AsyncContextError", "Operacao assincrona fora do contexto do runtime."));
}
bool AsyncContext::post(std::function<void()> task)
{
    if (!alive)
        return false;
    try
    {
        dispatcher.publicar(std::move(task));
        return true;
    }
    catch (...)
    {
        return false;
    }
}
void AsyncContext::background(std::function<void()> work)
{
    requireOwner();
    if (workers.empty())
        for (int i = 0; i < 4; ++i)
            workers.emplace_back([this]
                                 {
            while (auto job=jobs.waitPop())
            {
                try { (*job)(); } catch (...) { /* completion is owned by each transport job */ }
                --io;
            } });
    ++io;
    if (!jobs.push(std::move(work)))
    {
        --io;
        throw ValueError(errorValue("AsyncQueueError", "Fila assincrona cheia (128 operacoes aguardando)."));
    }
}
std::shared_ptr<AsyncValue> AsyncContext::create(const std::string &type)
{
    requireOwner();
    auto value = std::make_shared<AsyncValue>(shared_from_this(), type);
    track(value);
    return value;
}
void AsyncContext::track(const std::shared_ptr<AsyncValue> &value)
{
    requireOwner();
    pending.emplace(value.get(), value);
}
void AsyncContext::settled(AsyncValue *value, bool rejected)
{
    requireOwner();
    const auto found = pending.find(value);
    if (found != pending.end())
    {
        if (rejected)
            unhandled[value] = found->second;
        pending.erase(found);
    }
}
void AsyncContext::observed(AsyncValue *value)
{
    requireOwner();
    unhandled.erase(value);
}
bool AsyncContext::pump()
{
    requireOwner();
    if (pumping)
        return false;
    pumping = true;
    bool ran = false;
    try
    {
        ran = dispatcher.processarUma();
    }
    catch (...)
    {
        pumping = false;
        throw;
    }
    pumping = false;
    return ran;
}
bool AsyncContext::active() const { return !pending.empty() || io.load() != 0 || dispatcher.pendentes() != 0; }
Value AsyncContext::await(const std::shared_ptr<AsyncValue> &value)
{
    requireOwner();
    // Await may re-enter the owner dispatcher while another flow is suspended.
    while (value->pending())
    {
        if (TimeRuntime::paradaFoiSolicitada())
        {
            value->cancel();
            break;
        }
        if (tick)
            tick();
        if (!dispatcher.processarUma())
        {
            if (!io.load())
                throw ValueError(errorValue("AsyncStateError", "Fluxo nao pode concluir: dependencia assincrona circular ou sem produtor."));
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    observed(value.get());
    if (value->state() != AsyncValue::State::Fulfilled)
        throw ValueError(value->result());
    return value->result();
}
void AsyncContext::drain()
{
    requireOwner();
    while (active())
    {
        if (TimeRuntime::paradaFoiSolicitada())
        {
            auto copy = pending;
            for (auto &entry : copy)
                entry.second->cancel();
        }
        if (tick)
            tick();
        if (!pump())
        {
            if (!io.load() && !pending.empty())
                throw ValueError(errorValue("AsyncStateError", "Dependencia assincrona sem produtor."));
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    if (!unhandled.empty())
    {
        Value error = unhandled.begin()->second->result();
        unhandled.clear();
        throw ValueError(std::move(error));
    }
}
void AsyncContext::shutdown()
{
    if (!alive.exchange(false))
        return;
    for (auto &entry : pending)
        entry.second->forget();
    jobs.close();
    for (auto &worker : workers)
        if (worker.joinable())
            worker.join();
    dispatcher.parar();
    dispatcher.descartarPendentes();
    pending.clear();
    unhandled.clear();
    callbackFactory = {};
    tick = {};
}

AsyncValue::AsyncValue(std::shared_ptr<AsyncContext> context, std::string type)
    : NativeObject(std::move(type)), owner(std::move(context)) {}
std::shared_ptr<AsyncContext> AsyncValue::context() const
{
    auto ctx = owner.lock();
    if (!ctx)
        throw ValueError(errorValue("AsyncContextError", "Contexto assincrono encerrado."));
    ctx->requireOwner();
    return ctx;
}
std::string AsyncValue::representar() const
{
    return "<" + tipo() + " " + (state_ == State::Pending ? "pending" : state_ == State::Fulfilled ? "fulfilled"
                                                                    : state_ == State::Cancelled   ? "cancelled"
                                                                                                   : "rejected") +
           ">";
}
std::string AsyncValue::paraJson() const
{
    throw JLRuntimeError(JLErrorCode::TYPE, "Valor assincrono nao e JSON; use seu resultado.", "async");
}
void AsyncValue::resolve(Value value)
{
    auto ctx = context();
    if (!pending())
        return;
    auto other = value.tipo == ValueType::NATIVE_OBJECT ? std::dynamic_pointer_cast<AsyncValue>(value.nativo) : nullptr;
    if (other)
    {
        if (other.get() == this)
        {
            reject(errorValue("AsyncCycleError", "Retorno assincrono circular."));
            return;
        }
        other->forward(shared_from_this());
        return;
    }
    result_ = std::move(value);
    state_ = State::Fulfilled;
    cancellation = {};
    ctx->settled(this, false);
    auto handlers = std::move(continuations);
    for (auto &handler : handlers)
        dispatch(std::move(handler));
}
void AsyncValue::reject(Value value, bool cancelled)
{
    auto ctx = context();
    if (!pending())
        return;
    result_ = std::move(value);
    state_ = cancelled ? State::Cancelled : State::Rejected;
    cancellation = {};
    ctx->settled(this, !handled);
    auto handlers = std::move(continuations);
    for (auto &handler : handlers)
        dispatch(std::move(handler));
}
bool AsyncValue::cancel()
{
    context();
    if (!pending())
        return false;
    if (cancellation)
        cancellation();
    ErrorInfo info;
    info.type = "AsyncCancelError";
    info.message = "Operacao cancelada.";
    info.cancelled = true;
    reject(cancellationReason.tipo == ValueType::NULL_VALUE ? errorValue(std::move(info)) : cancellationReason, true);
    return true;
}
void AsyncValue::forget()
{
    if (cancellation)
        cancellation();
    cancellation = {};
    continuations.clear();
}
bool AsyncValue::possuiPropriedade(const std::string &name) const
{
    return name == "carregando" || name == "loading" || name == "feito" || name == "done" || name == "falhou" || name == "failed" ||
           name == "cancelado" || name == "cancelled" || name == "res" || name == "erro" || name == "error";
}
Value AsyncValue::obterPropriedade(const std::string &name) const
{
    context();
    if (name == "carregando" || name == "loading")
        return Value::fromBoolean(pending());
    if (name == "feito" || name == "done")
        return Value::fromBoolean(state_ == State::Fulfilled);
    if (name == "falhou" || name == "failed")
        return Value::fromBoolean(state_ == State::Rejected);
    if (name == "cancelado" || name == "cancelled")
        return Value::fromBoolean(state_ == State::Cancelled);
    if (name == "res")
        return state_ == State::Fulfilled ? result_ : Value::null();
    if (name == "erro" || name == "error")
        return state_ == State::Rejected || state_ == State::Cancelled ? result_ : Value::null();
    return NativeObject::obterPropriedade(name);
}
bool AsyncValue::possuiMetodo(const std::string &name) const
{
    return name == "entao" || name == "then" || name == "pegar" || name == "catch" || name == "fim" || name == "finally" || name == "cancel" || name == "cancelar";
}
void AsyncValue::attach(Continuation continuation)
{
    auto ctx = context();
    handled = true;
    ctx->observed(this);
    if (pending())
        continuations.push_back(std::move(continuation));
    else
        dispatch(std::move(continuation));
}
void AsyncValue::forward(const std::shared_ptr<AsyncValue> &target)
{
    attach(Continuation{Continuation::Forward, {}, target});
}
void AsyncValue::dispatch(Continuation continuation)
{
    auto self = shared_from_this();
    context()->post([self, continuation = std::move(continuation)]() mutable
                    {
        auto next=continuation.next;
        if(!next->pending())return;
        const bool success=self->state_==State::Fulfilled;
        try
        {
            if(continuation.kind==Continuation::Success && success)
                next->resolve(continuation.callback({self->result_}));
            else if(continuation.kind==Continuation::Failure && !success)
                next->resolve(continuation.callback({self->result_}));
            else if(continuation.kind==Continuation::Finally)
            {
                auto ignored=continuation.callback({});
                if(auto async=ignored.tipo==ValueType::NATIVE_OBJECT?std::dynamic_pointer_cast<AsyncValue>(ignored.nativo):nullptr)
                {
                    // Wait for async cleanup, but preserve the original outcome.
                    async->context()->await(async);
                }
                if(success)next->resolve(self->result_);else next->reject(self->result_,self->state_==State::Cancelled);
            }
            else if(success)next->resolve(self->result_);
            else next->reject(self->result_,self->state_==State::Cancelled);
        }
        catch(const ValueError &error){next->reject(error.detail);}
        catch(const JLRuntimeError &error)
        {ErrorInfo info;info.type="RuntimeError";info.message=error.what();info.code=error.code;next->reject(errorValue(std::move(info)));}
        catch(const std::exception &error){next->reject(errorValue("RuntimeError",error.what()));} });
}
Value AsyncValue::executarMetodo(const std::string &name, const std::vector<Value> &args)
{
    auto ctx = context();
    if (name == "cancel" || name == "cancelar")
    {
        NativeValidation::count(args.size(), 0, 0, name);
        return Value::fromBoolean(cancel());
    }
    if (!possuiMetodo(name))
        return NativeObject::executarMetodo(name, args);
    NativeValidation::count(args.size(), 1, 1, name);
    if (args[0].tipo != ValueType::FUNCTION || !args[0].funcao || !ctx->callbackFactory)
        throw JLRuntimeError(JLErrorCode::TYPE, "Pipeline exige uma funcao de callback.", name);
    auto next = ctx->create();
    auto kind = name == "entao" || name == "then" ? Continuation::Success : name == "pegar" || name == "catch" ? Continuation::Failure
                                                                                                               : Continuation::Finally;
    attach(Continuation{kind, ctx->callbackFactory(args[0].funcao), next});
    return Value::fromNative(next);
}
