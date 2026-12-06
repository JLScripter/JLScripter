#pragma once
#include <cstddef>
#include <functional>
namespace jls::threads {
void submit(std::function<void()> job);
std::size_t concurrency();
std::size_t queueLimit();
} // namespace jls::threads
