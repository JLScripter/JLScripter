#include "runtime/core/scope.hpp"
#include "runtime/core/function.hpp"
#include "runtime/core/native_object.hpp"
#include "runtime/core/byte_buffer.hpp"
#include "runtime/core/list.hpp"
#include <iostream>
#include <stdexcept>

static void check(bool condition, const char *message)
{
    if (!condition)
        throw std::runtime_error(message);
}

// Destruction instrumentation, not a substitute for any production backend.
class LifetimeProbe final : public NativeObject
{
public:
    explicit LifetimeProbe(int &destroyed) : NativeObject("lifetime-probe"), destroyed(destroyed) {}
    ~LifetimeProbe() override { ++destroyed; }

private:
    int &destroyed;
};

int main()
{
    try
    {
        std::weak_ptr<List> textList;
        Value alias;
        {
            auto storage = std::make_shared<List>();
            storage->adicionar(Value::fromString("owned String result"));
            textList = storage;
            const auto result = Value::fromOwnedLista(storage);
            alias = result;
        }
        check(!textList.expired() && alias.lista->tamanho() == 1, "String list lost its owner during Value copy");
        alias = Value::null();
        check(textList.expired(), "String list ownership leaked after the final Value was released");
        Scope root;
        {
            Scope child(&root);
            bool rejected = false;
            try
            {
                child.encerrar();
            }
            catch (const std::logic_error &)
            {
                rejected = true;
            }
            check(rejected, "nested scope cannot shut down the runtime");
        }
        std::weak_ptr<Function> function;
        std::weak_ptr<Scope> environment;
        std::weak_ptr<ByteBuffer> bytes;
        int destroyed = 0;
        {
            Scope local(&root);
            local.definir("self", Value::null());
            local.definir("number", Value::fromNumber(1));
            local.definir("resource", Value::fromNative(std::make_shared<LifetimeProbe>(destroyed)));
            auto data = Value::fromBytes({0, 255, 65});
            bytes = data.bytes;
            local.definir("data", data);
            auto captured = Scope::capturar(&local, &root);
            environment = captured;
            auto callback = Value::fromFunction(new Function("cycle", {}, nullptr, captured));
            function = callback.funcaoRetida;
            local.atribuir("self", callback);
            local.atribuir("number", Value::fromNumber(42));
            check(captured->obter("number").numero == 42, "closure must see updated binding");
            root.definir("callback", callback);
        }
        check(!environment.expired() && !function.expired() && !bytes.expired(), "live closure lost values");
        check(root.capturasVivas() == 1 && destroyed == 0, "registry/lifetime before shutdown");
        root.encerrar();
        check(environment.expired() && function.expired() && bytes.expired(), "closure cycle leaked after shutdown");
        check(root.capturasVivas() == 0 && destroyed == 1, "captured native resource not destroyed");
        root.encerrar(); // Shutdown must be idempotent.
        check(destroyed == 1, "double destruction");
        for (int i = 0; i < 10000; ++i)
        {
            Scope local(&root);
            local.definir("self", Value::null());
            auto outer = Scope::capturar(&local, &root);
            Scope inner(outer.get());
            inner.definir("resource", Value::fromNative(std::make_shared<LifetimeProbe>(destroyed)));
            auto captured = Scope::capturar(&inner, &root);
            auto callback = Value::fromFunction(new Function("nested", {}, nullptr, captured));
            local.atribuir("self", callback);
        }
        check(root.capturasVivas() > 0, "cycle audit failed to reproduce retained scopes");
        root.encerrar();
        check(root.capturasVivas() == 0 && destroyed == 10001, "nested cycles/resources leaked");
        std::cout << "SCOPE_LIFETIME_OK: 10000 nested closure cycles reclaimed at shutdown\n";
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
