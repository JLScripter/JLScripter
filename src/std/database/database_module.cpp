#include "database_module.hpp"

#include "sqlite_database.hpp"
#include "../common/module_utils.hpp"
#include "../../runtime/module.hpp"

#include <memory>

Module *DatabaseModule::criar()
{
    auto *database = new Module("database");
    database->definirNativo("sqlite", [](const std::vector<Value> &argumentos) {
        ModuleUtils::quantidade(argumentos, 1, 1, "database.sqlite");
        return Value::fromNative(std::make_shared<SQLiteDatabase>(
            ModuleUtils::texto(argumentos, 0, "database.sqlite")));
    });
    return database;
}
