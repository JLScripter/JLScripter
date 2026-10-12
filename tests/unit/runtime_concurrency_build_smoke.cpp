#include "runtime/concurrency/runtime_dispatcher.hpp"
#include "runtime/concurrency/task_queue.hpp"

#include <iostream>
#include <thread>

int main()
{
    TaskQueue<int> queue(1);
    if (!queue.push(7) || queue.push(8))
        return 1;
    if (queue.waitPop() != 7)
        return 2;
    std::thread producer([&queue]
                         { queue.push(9); queue.close(); });
    if (queue.waitPop() != 9 || queue.waitPop().has_value())
        return 3;
    producer.join();
    if (queue.push(10))
        return 4;

    RuntimeDispatcher dispatcher;
    std::thread worker([&dispatcher]
                       { dispatcher.esperarEProcessarUma(); });
    const int result = dispatcher.executar([]
                                           { return 42; });
    worker.join();
    if (result != 42 || dispatcher.pendentes() != 0)
        return 5;
    dispatcher.parar();
    if (!dispatcher.parando())
        return 6;
    std::cout << "CONCURRENCY_BUILD_OK\n";
    return 0;
}
