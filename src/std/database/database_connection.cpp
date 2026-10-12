#include "std/database/database_connection.hpp"
#include "std/common/module_utils.hpp"
#include "runtime/core/list.hpp"

DatabaseConnection::DatabaseConnection(std::unique_ptr<DatabaseDriver> backend)
    : NativeObject("database." + backend->name()), driver(std::move(backend)) {}

bool DatabaseConnection::possuiPropriedade(const std::string& name) const
{
    return name == "driver" || name == "provedor";
}

Value DatabaseConnection::obterPropriedade(const std::string& name) const
{
    if (possuiPropriedade(name)) return Value::fromString(driver->name());
    return NativeObject::obterPropriedade(name);
}

bool DatabaseConnection::possuiMetodo(const std::string& name) const
{
    return name == "executar" || name == "execute" || name == "buscar" || name == "query" ||
        name == "buscarUm" || name == "queryOne" || name == "iniciar" || name == "begin" ||
        name == "confirmar" || name == "commit" || name == "cancelar" || name == "rollback" ||
        name == "fechar" || name == "close" || name == "ultimoId" || name == "lastId" ||
        name == "alterados" || name == "changes" || name == "capacidades" || name == "capabilities";
}

Value DatabaseConnection::executarMetodo(const std::string& name, const std::vector<Value>& arguments)
{
    std::lock_guard<std::mutex> lock(mutex);
    const std::string method = "database." + name;
    if (name == "executar" || name == "execute" || name == "buscar" || name == "query" ||
        name == "buscarUm" || name == "queryOne")
    {
        ModuleUtils::quantidade(arguments, 1, 2, method);
        const auto sql = ModuleUtils::texto(arguments, 0, method);
        if (sql.find('\0') != std::string::npos)
            throw JLRuntimeError(JLErrorCode::ARGUMENT, "SQL não pode conter byte nulo.", method);
        std::vector<Value> parameters;
        if (arguments.size() == 2 && arguments[1].tipo != ValueType::NULL_VALUE)
        {
            if (arguments[1].tipo != ValueType::LISTA || !arguments[1].lista)
                throw JLRuntimeError(JLErrorCode::ARGUMENT, "Parâmetros SQL devem ser uma lista.", method);
            parameters = arguments[1].lista->valores;
        }
        if (name == "executar" || name == "execute") return driver->execute(sql, parameters);
        return driver->query(sql, parameters, name == "buscarUm" || name == "queryOne");
    }
    if (!possuiMetodo(name)) return NativeObject::executarMetodo(name, arguments);
    ModuleUtils::quantidade(arguments, 0, 0, method);
    if (name == "capacidades" || name == "capabilities") return driver->capabilities();
    if (name == "fechar" || name == "close") { driver->close(); return Value::null(); }
    if (name == "ultimoId" || name == "lastId") return driver->lastId();
    if (name == "alterados" || name == "changes") return driver->changes();
    if (name == "iniciar" || name == "begin") driver->begin();
    else if (name == "confirmar" || name == "commit") driver->commit();
    else driver->rollback();
    return Value::fromBoolean(true);
}
