#pragma once

#include "std/database/database_driver.hpp"

#include <string>

struct sqlite3;
struct sqlite3_stmt;

class SQLiteDatabase final : public DatabaseDriver
{
public:
    explicit SQLiteDatabase(const std::string &caminho);
    ~SQLiteDatabase() override;

    std::string name() const override { return "sqlite"; }
    Value capabilities() const override;
    Value execute(const std::string &sql, const std::vector<Value> &parameters) override;
    Value query(const std::string &sql, const std::vector<Value> &parameters, bool one) override;
    void begin() override;
    void commit() override;
    void rollback() override;
    void close() override;
    Value lastId() override;
    Value changes() override;

private:
    sqlite3 *banco = nullptr;

    void garantirAberto(const std::string &metodo) const;
    sqlite3_stmt *preparar(const std::string &sql) const;
    void vincular(sqlite3_stmt *statement, const std::vector<Value> &parametros) const;
    Value comandoTransacao(const char *sql, const std::string &metodo);
};
