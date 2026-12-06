#pragma once
#include "std/database/database_driver.hpp"
#include <filesystem>
#include <memory>
class PostgreSQLDatabase final : public DatabaseDriver
{
public:
    PostgreSQLDatabase(const std::filesystem::path &library, const std::string &uri);
    ~PostgreSQLDatabase() override;
    std::string name() const override { return "postgresql"; }
    Value capabilities() const override;
    Value execute(const std::string &, const std::vector<Value> &) override;
    Value query(const std::string &, const std::vector<Value> &, bool one) override;
    void begin() override;
    void commit() override;
    void rollback() override;
    void close() override;
    Value lastId() override;
    Value changes() override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
