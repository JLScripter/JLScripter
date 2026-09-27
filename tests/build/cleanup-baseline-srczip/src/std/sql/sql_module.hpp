#pragma once

#include "../../runtime/module.hpp"
#include "../../runtime/native_object.hpp"

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

// Camada de dialeto e geração; não contém banco próprio nem armazena registros.
class SqlDatabase
{
public:
    explicit SqlDatabase(std::unordered_map<std::string, std::string> configuracao);
    const std::string& tipo() const;
    bool conectado() const;
    void desconectar();
    void reconectar();
    std::string sql(const std::string& comando) const;
private:
    std::unordered_map<std::string, std::string> configuracao;
    bool ativo = true;
};

class SqlTable
{
public:
    SqlTable(std::shared_ptr<SqlDatabase> banco, std::string nome);
    Value executar(const std::string& metodo, const std::vector<Value>& argumentos) const;
private:
    std::shared_ptr<SqlDatabase> banco;
    std::string nome;
};

class SqlModule
{
public:
    static Module* criar();
};
