#include "std/database/database_module.hpp"

#include "runtime/core/module.hpp"
#include "runtime/modules/integration_registry.hpp"
#include "std/common/module_utils.hpp"
#include "std/database/database_connection.hpp"
#include "std/database/postgresql_database.hpp"
#include "std/database/sql_integer.hpp"
#include "std/database/sqlite_database.hpp"

#include <algorithm>
#include <cctype>
#include <memory>

Module *DatabaseModule::criar() {
  auto *database = new Module("database");
  database->definirNativo("sqlite", [](const std::vector<Value> &argumentos) {
    ModuleUtils::quantidade(argumentos, 1, 1, "database.sqlite");
    return Value::fromNative(
        std::make_shared<DatabaseConnection>(std::make_unique<SQLiteDatabase>(
            ModuleUtils::texto(argumentos, 0, "database.sqlite"))));
  });
  database->definirNativo("int64", [](const std::vector<Value> &args) {
    ModuleUtils::quantidade(args, 1, 1, "database.int64");
    return Value::fromNative(
        std::make_shared<SqlInteger>(SqlInteger::parse(args[0])));
  });
  database->definirAliasNativo("inteiro64", "int64");
  const auto context = jls::packages::IntegrationRegistry::context();
  database->definirNativo("connect", [context](const std::vector<Value> &args) {
    ModuleUtils::quantidade(args, 1, 1, "database.connect");
    const auto uri = ModuleUtils::texto(args, 0, "database.connect");
    const auto separator = uri.find("://");
    if (separator == std::string::npos || uri.find('\0') != std::string::npos)
      throw JLRuntimeError(JLErrorCode::ARGUMENT,
                           "database.connect exige URI valida.",
                           "database.connect", "uri", {}, {}, {},
                           "Use sqlite://dados.db ou DATABASE_URL via #env.");
    std::string scheme = uri.substr(0, separator);
    std::transform(
        scheme.begin(), scheme.end(), scheme.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (scheme == "sqlite") {
      auto path = uri.substr(separator + 3);
      if (path.empty())
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "URI SQLite sem caminho.",
                             "database.connect");
      std::string decoded;
      for (std::size_t i = 0; i < path.size(); ++i) {
        if (path[i] == '%') {
          if (i + 2 >= path.size() ||
              !std::isxdigit(static_cast<unsigned char>(path[i + 1])) ||
              !std::isxdigit(static_cast<unsigned char>(path[i + 2])))
            throw JLRuntimeError(JLErrorCode::ARGUMENT,
                                 "Escape invalido na URI SQLite.",
                                 "database.connect");
          const auto c =
              static_cast<char>(std::stoi(path.substr(i + 1, 2), nullptr, 16));
          if (!c)
            throw JLRuntimeError(JLErrorCode::ARGUMENT,
                                 "URI SQLite contem NUL.", "database.connect");
          decoded += c;
          i += 2;
        } else
          decoded += path[i];
      }
#ifdef _WIN32
      if (decoded.size() > 3 && decoded[0] == '/' &&
          std::isalpha(static_cast<unsigned char>(decoded[1])) &&
          decoded[2] == ':')
        decoded.erase(0, 1);
#endif
      return Value::fromNative(std::make_shared<DatabaseConnection>(
          std::make_unique<SQLiteDatabase>(decoded)));
    }
    if (scheme == "postgres")
      scheme = "postgresql";
    if (scheme != "postgresql" && scheme != "mysql" && scheme != "mariadb" &&
        scheme != "sqlserver")
      throw JLRuntimeError(JLErrorCode::DRIVER_INCOMPATIBLE,
                           "Protocolo SQL nao suportado.", "database.connect");
    const auto provider =
        jls::packages::IntegrationRegistry::find("database:" + scheme, context);
    if (!provider)
      throw JLRuntimeError(
          JLErrorCode::PROVIDER_MISSING,
          "O driver " + scheme + " nao esta instalado neste projeto.",
          "database.connect", {}, {}, {}, {}, "Execute: jls install " + scheme);
    if (scheme == "postgresql" && provider->kind == "libpq")
      return Value::fromNative(std::make_shared<DatabaseConnection>(
          std::make_unique<PostgreSQLDatabase>(provider->entry, uri)));
    throw JLRuntimeError(
        JLErrorCode::DRIVER_INCOMPATIBLE,
        "Provider instalado nao possui adaptador SQL compativel: " +
            provider->kind,
        "database.connect");
  });
  database->definirAliasNativo("conectar", "connect");
  return database;
}
