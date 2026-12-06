#pragma once
#include "runtime/core/native_object.hpp"
#include "runtime/core/value.hpp"
#include "runtime/concurrency/runtime_dispatcher.hpp"
#include "runtime/concurrency/task_queue.hpp"
#include <atomic>
#include <functional>
#include <map>
#include <thread>

class Function;
class AsyncValue;
using AsyncCallback = std::function<Value(const std::vector<Value> &)>;
using AsyncCallbackFactory = std::function<AsyncCallback(Function *)>;

// Only the owner thread touches Values, closures or settlement. I/O jobs carry
// plain transport data and publish completion to this existing dispatcher.
class AsyncContext final : public std::enable_shared_from_this<AsyncContext>
{
public:
    AsyncContext();
    ~AsyncContext();
    AsyncCallbackFactory callbackFactory;
    std::function<void()> tick;
    bool post(std::function<void()> task);
    bool pump();
    void background(std::function<void()> work);
    std::shared_ptr<AsyncValue> create(const std::string &type = "AsyncValue");
    void track(const std::shared_ptr<AsyncValue> &value);
    Value await(const std::shared_ptr<AsyncValue> &value);
    void drain();
    void shutdown();
    void settled(AsyncValue *value, bool rejected);
    void observed(AsyncValue *value);
    bool active() const;
    void requireOwner() const;
private:
    const std::thread::id owner;
    std::atomic<bool> alive{true};
    RuntimeDispatcher dispatcher;
    TaskQueue<std::function<void()>> jobs{128};
    std::vector<std::thread> workers;
    std::atomic<std::size_t> io{0};
    std::map<AsyncValue *, std::shared_ptr<AsyncValue>> pending, unhandled;
    bool pumping = false;
};

class AsyncValue : public NativeObject, public std::enable_shared_from_this<AsyncValue>
{
public:
    enum class State { Pending, Fulfilled, Rejected, Cancelled };
    AsyncValue(std::shared_ptr<AsyncContext> context, std::string type = "AsyncValue");
    State state() const { return state_; }
    bool pending() const { return state_ == State::Pending; }
    const Value &result() const { return result_; }
    void resolve(Value result);
    void reject(Value error, bool cancelled = false);
    bool cancel();
    void onCancel(std::function<void()> callback, Value reason = Value::null()) { cancellation = std::move(callback); cancellationReason = std::move(reason); }
    void forget();
    std::shared_ptr<AsyncContext> context() const;
    std::string representar() const override;
    std::string paraJson() const override;
    bool possuiPropriedade(const std::string &name) const override;
    Value obterPropriedade(const std::string &name) const override;
    bool possuiMetodo(const std::string &name) const override;
    Value executarMetodo(const std::string &name, const std::vector<Value> &args) override;
    // Internal forwarding, also used to assimilate callback/flow return values.
    void forward(const std::shared_ptr<AsyncValue> &target);
private:
    struct Continuation
    {
        enum Kind { Success, Failure, Finally, Forward } kind;
        AsyncCallback callback;
        std::shared_ptr<AsyncValue> next;
    };
    std::weak_ptr<AsyncContext> owner;
    State state_ = State::Pending;
    Value result_;
    bool handled = false;
    std::vector<Continuation> continuations;
    std::function<void()> cancellation;
    Value cancellationReason;
    void attach(Continuation continuation);
    void dispatch(Continuation continuation);
};
