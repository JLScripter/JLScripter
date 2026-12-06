#pragma once

#include "runtime/core/value.hpp"

#include <string>
#include <vector>

// SQL backends own one connection. The language-facing adapter serializes access;
// drivers do not depend on interpreter aliases, argument dispatch or module state.
class DatabaseDriver
{
public:
    virtual ~DatabaseDriver() = default;
    virtual std::string name() const = 0;
    virtual Value capabilities() const = 0;
    virtual Value execute(const std::string &sql, const std::vector<Value> &parameters) = 0;
    virtual Value query(const std::string &sql, const std::vector<Value> &parameters, bool one) = 0;
    virtual void begin() = 0;
    virtual void commit() = 0;
    virtual void rollback() = 0;
    virtual void close() = 0;
    virtual Value lastId() = 0;
    virtual Value changes() = 0;
};
