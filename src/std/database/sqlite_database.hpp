#pragma once

#include "../../runtime/native_object.hpp"

#include <mutex>
#include <string>

struct sqlite3;
struct sqlite3_stmt;

class SQLiteDatabase final : public NativeObject
{
public:
    explicit SQLiteDatabase(const std::string &caminho);
    ~SQLiteDatabase() override;

    bool possuiMetodo(const std::string &nome) const override;
    Value executarMetodo(const std::string &nome, const std::vector<Value> &argumentos) override;

private:
    sqlite3 *banco = nullptr;
    mutable std::mutex mutex;

    void garantirAberto(const std::string &metodo) const;
    sqlite3_stmt *preparar(const std::string &sql) const;
    void vincular(sqlite3_stmt *statement, const Value &parametros) const;
    Value executar(const std::vector<Value> &argumentos);
    Value buscar(const std::vector<Value> &argumentos, bool apenasUm);
    Value comandoTransacao(const char *sql, const std::string &metodo);
    void fechar();
};
