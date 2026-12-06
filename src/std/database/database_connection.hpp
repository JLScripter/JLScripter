#pragma once

#include "runtime/core/native_object.hpp"
#include "std/database/database_driver.hpp"

#include <memory>
#include <mutex>

class DatabaseConnection final : public NativeObject
{
public:
    explicit DatabaseConnection(std::unique_ptr<DatabaseDriver> driver);
    bool possuiPropriedade(const std::string &name) const override;
    Value obterPropriedade(const std::string &name) const override;
    bool possuiMetodo(const std::string &name) const override;
    Value executarMetodo(const std::string &name, const std::vector<Value> &arguments) override;

private:
    std::unique_ptr<DatabaseDriver> driver;
    mutable std::mutex mutex;
    bool transaction=false;
};
