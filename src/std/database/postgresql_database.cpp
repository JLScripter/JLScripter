#include "std/database/postgresql_database.hpp"
#include "diagnostics/runtime_error.hpp"
#include "runtime/core/byte_buffer.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include "std/database/sql_integer.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <limits>
#include <regex>
#include <sstream>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace {
struct PGconn;
struct PGresult;
[[noreturn]] void sqlError(const std::string &message) {
  throw JLRuntimeError(JLErrorCode::DATABASE, message, "database.postgresql",
                       {}, {}, {}, {},
                       "Confira o servidor, DATABASE_URL, SQL e parametros; "
                       "credenciais nao sao exibidas.");
}
std::string placeholders(const std::string &sql) {
  std::string result;
  int parameter = 0;
  bool native = false;
  std::size_t i = 0;
  while (i < sql.size()) {
    if (sql[i] == '\'' || sql[i] == '"') {
      const auto quote = sql[i];
      result += sql[i++];
      while (i < sql.size()) {
        const char c = sql[i++];
        result += c;
        if (c == '\\' && i < sql.size()) {
          result += sql[i++];
          continue;
        }
        if (c == quote) {
          if (i < sql.size() && sql[i] == quote) {
            result += sql[i++];
            continue;
          }
          break;
        }
      }
      continue;
    }
    if (sql.compare(i, 2, "--") == 0) {
      const auto end = sql.find('\n', i);
      result += sql.substr(i, end == std::string::npos ? end : end - i);
      i = end == std::string::npos ? sql.size() : end;
      continue;
    }
    if (sql.compare(i, 2, "/*") == 0) {
      int depth = 1;
      result += "/*";
      i += 2;
      while (i < sql.size() && depth) {
        if (sql.compare(i, 2, "/*") == 0) {
          ++depth;
          result += "/*";
          i += 2;
        } else if (sql.compare(i, 2, "*/") == 0) {
          --depth;
          result += "*/";
          i += 2;
        } else
          result += sql[i++];
      }
      continue;
    }
    if (sql[i] == '$') {
      const auto end = sql.find('$', i + 1);
      if (end != std::string::npos) {
        const auto tag = sql.substr(i, end - i + 1);
        if (std::regex_match(tag,
                             std::regex("\\$(?:[A-Za-z_][A-Za-z0-9_]*)?\\$"))) {
          const auto close = sql.find(tag, end + 1);
          const auto finish =
              close == std::string::npos ? sql.size() : close + tag.size();
          result += sql.substr(i, finish - i);
          i = finish;
          continue;
        }
      }
      if (i + 1 < sql.size() &&
          std::isdigit(static_cast<unsigned char>(sql[i + 1])))
        native = true;
    }
    if (sql[i] == '?' &&
        (i + 1 == sql.size() || (sql[i + 1] != '|' && sql[i + 1] != '&'))) {
      result += "$" + std::to_string(++parameter);
      ++i;
    } else
      result += sql[i++];
  }
  // Native $n preserves PostgreSQL JSON '?' operators unchanged.
  return native ? sql : result;
}
} // namespace
struct PostgreSQLDatabase::Impl {
#ifdef _WIN32
  HMODULE library = nullptr;
#else
  void *library = nullptr;
#endif
  PGconn *connection = nullptr;
  double changed = 0;
  PGconn *(*connect)(const char *const *, const char *const *, int) = nullptr;
  int (*status)(const PGconn *) = nullptr;
  void (*finish)(PGconn *) = nullptr;
  char *(*error)(const PGconn *) = nullptr;
  int (*encoding)(PGconn *, const char *) = nullptr;
  PGresult *(*exec)(PGconn *, const char *, int, const unsigned int *,
                    const char *const *, const int *, const int *,
                    int) = nullptr;
  int (*resultStatus)(const PGresult *) = nullptr;
  char *(*resultError)(const PGresult *) = nullptr;
  char *(*errorField)(const PGresult *, int) = nullptr;
  void (*clear)(PGresult *) = nullptr;
  int (*rows)(const PGresult *) = nullptr;
  int (*columns)(const PGresult *) = nullptr;
  char *(*fieldName)(const PGresult *, int) = nullptr;
  unsigned int (*fieldType)(const PGresult *, int) = nullptr;
  int (*isNull)(const PGresult *, int, int) = nullptr;
  char *(*cell)(const PGresult *, int, int) = nullptr;
  int (*length)(const PGresult *, int, int) = nullptr;
  char *(*commandRows)(PGresult *) = nullptr;
  template <class T> void bind(T &target, const char *symbol) {
#ifdef _WIN32
    const auto address = GetProcAddress(library, symbol);
    static_assert(sizeof(target) == sizeof(address),
                  "Windows function pointer ABI");
    std::memcpy(&target, &address, sizeof(target));
#else
    target = reinterpret_cast<T>(dlsym(library, symbol));
#endif
    if (!target)
      throw JLRuntimeError(JLErrorCode::DRIVER_INCOMPATIBLE,
                           std::string("libpq sem simbolo obrigatorio: ") +
                               symbol,
                           "database.connect");
  }
  ~Impl() {
    if (connection && finish)
      finish(connection);
#ifdef _WIN32
    if (library)
      FreeLibrary(library);
#else
    if (library)
      dlclose(library);
#endif
  }
  PGresult *perform(const std::string &sql, const std::vector<Value> &params) {
    if (!connection)
      sqlError("Conexao PostgreSQL fechada.");
    if (params.size() > 65535)
      sqlError("Quantidade excessiva de parametros.");
    std::vector<std::string> storage(params.size());
    std::vector<const char *> values(params.size());
    std::vector<unsigned int> types(params.size());
    std::vector<int> sizes(params.size()), formats(params.size());
    for (std::size_t i = 0; i < params.size(); ++i) {
      const auto &v = params[i];
      switch (v.tipo) {
      case ValueType::NULL_VALUE:
        values[i] = nullptr;
        continue;
      case ValueType::STRING:
        storage[i] = v.texto;
        if (v.texto.find('\0') != std::string::npos)
          throw JLRuntimeError(JLErrorCode::ARGUMENT,
                               "Parametro textual PostgreSQL contem NUL.",
                               "database.query");
        break;
      case ValueType::NUMBER: {
        if (!std::isfinite(v.numero))
          throw JLRuntimeError(JLErrorCode::ARGUMENT, "Numero SQL nao finito.",
                               "database.query");
        if (std::floor(v.numero) == v.numero &&
            std::abs(v.numero) > 9007199254740991.0)
          throw JLRuntimeError(JLErrorCode::ARGUMENT,
                               "SqlPrecisionError: use database.int64(texto) "
                               "para inteiros grandes.",
                               "database.bind");
        std::ostringstream s;
        s << std::setprecision(17) << v.numero;
        storage[i] = s.str();
        break;
      }
      case ValueType::BOOLEAN:
        storage[i] = v.booleano ? "true" : "false";
        break;
      case ValueType::NATIVE_OBJECT: {
        const auto integer = std::dynamic_pointer_cast<SqlInteger>(v.nativo);
        if (!integer)
          throw JLRuntimeError(JLErrorCode::ARGUMENT,
                               "Tipo SQL nativo nao suportado.",
                               "database.bind");
        storage[i] = integer->representar();
        types[i] = 20;
        break;
      }
      case ValueType::DURATION:
        storage[i] = std::to_string(v.duracaoMs);
        break;
      case ValueType::BYTES:
        if (!v.bytes)
          sqlError("Buffer SQL invalido.");
        if (!v.bytes->data().empty())
          storage[i].assign(
              reinterpret_cast<const char *>(v.bytes->data().data()),
              v.bytes->data().size());
        types[i] = 17;
        formats[i] = 1;
        break;
      default:
        throw JLRuntimeError(JLErrorCode::ARGUMENT,
                             "Tipo de parametro SQL nao suportado.",
                             "database.query");
      }
      if (storage[i].size() >
          static_cast<std::size_t>(std::numeric_limits<int>::max()))
        sqlError("Parametro SQL excessivo.");
      values[i] = storage[i].c_str();
      sizes[i] = static_cast<int>(storage[i].size());
    }
    const auto translated = placeholders(sql);
    auto *result =
        exec(connection, translated.c_str(), static_cast<int>(params.size()),
             types.data(), values.data(), sizes.data(), formats.data(), 0);
    if (!result)
      sqlError("PostgreSQL nao produziu resposta.");
    const auto code = resultStatus(result);
    if (code != 1 && code != 2) {
      const char *state = errorField(result, 'C');
      const std::string reason =
          state ? std::string("SQLSTATE ") + state : "falha SQL sem codigo";
      clear(result);
      sqlError("PostgreSQL rejeitou o comando: " + reason);
    }
    const char *count = commandRows(result);
    changed = count && *count ? std::strtod(count, nullptr) : 0;
    return result;
  }
  Value value(PGresult *result, int row, int col) {
    if (isNull(result, row, col))
      return Value::null();
    const std::string text(cell(result, row, col), length(result, row, col));
    switch (fieldType(result, col)) {
    case 16:
      return Value::fromBoolean(text == "t");
    case 20:
      return sqlInteger(SqlInteger::parse(Value::fromString(text)));
    case 21:
    case 23:
    case 700:
    case 701:
    case 1700: {
      char *end = nullptr;
      const auto number = std::strtod(text.c_str(), &end);
      if (end == text.c_str() + text.size() && std::isfinite(number))
        return Value::fromNumber(number);
      return Value::fromString(text);
    }
    case 17: {
      if (text.compare(0, 2, "\\x") != 0)
        return Value::fromString(text);
      std::vector<std::uint8_t> bytes;
      for (std::size_t i = 2; i + 1 < text.size(); i += 2)
        bytes.push_back(static_cast<std::uint8_t>(
            std::stoul(text.substr(i, 2), nullptr, 16)));
      return Value::fromBytes(std::move(bytes));
    }
    default:
      return Value::fromString(text);
    }
  }
};
PostgreSQLDatabase::PostgreSQLDatabase(const std::filesystem::path &path,
                                       const std::string &uri)
    : impl(std::make_unique<Impl>()) {
#ifdef _WIN32
  auto nativePath = std::filesystem::absolute(path);
  nativePath.make_preferred();
  impl->library = LoadLibraryExW(nativePath.c_str(), nullptr,
                                 LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR |
                                     LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
#else
  impl->library = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
#endif
  if (!impl->library) {
#ifdef _WIN32
    const auto cause = " Windows loader: " + std::to_string(GetLastError());
#else
    const auto cause =
        std::string(" Loader: ") +
        (dlerror() ? "erro de dependencia nativa" : "indisponivel");
#endif
    throw JLRuntimeError(
        JLErrorCode::DRIVER_INCOMPATIBLE,
        "Nao foi possivel carregar libpq e suas dependencias." + cause +
            "; arquivo: " + path.u8string(),
        "database.connect", {}, {}, {}, {},
        "Reinstale postgresql para sua plataforma/arquitetura.");
  }
  impl->bind(impl->connect, "PQconnectdbParams");
  impl->bind(impl->status, "PQstatus");
  impl->bind(impl->finish, "PQfinish");
  impl->bind(impl->error, "PQerrorMessage");
  impl->bind(impl->encoding, "PQsetClientEncoding");
  impl->bind(impl->exec, "PQexecParams");
  impl->bind(impl->resultStatus, "PQresultStatus");
  impl->bind(impl->resultError, "PQresultErrorMessage");
  impl->bind(impl->errorField, "PQresultErrorField");
  impl->bind(impl->clear, "PQclear");
  impl->bind(impl->rows, "PQntuples");
  impl->bind(impl->columns, "PQnfields");
  impl->bind(impl->fieldName, "PQfname");
  impl->bind(impl->fieldType, "PQftype");
  impl->bind(impl->isNull, "PQgetisnull");
  impl->bind(impl->cell, "PQgetvalue");
  impl->bind(impl->length, "PQgetlength");
  impl->bind(impl->commandRows, "PQcmdTuples");
  const char *keys[] = {"dbname", "connect_timeout", nullptr};
  const char *values[] = {uri.c_str(), "5", nullptr};
  impl->connection = impl->connect(keys, values, 1);
  if (!impl->connection || impl->status(impl->connection) != 0)
    sqlError("Nao foi possivel conectar ao servidor PostgreSQL (timeout maximo "
             "de conexao: 5 s). Confira DATABASE_URL e o servidor.");
  if (impl->encoding(impl->connection, "UTF8") != 0)
    sqlError("Servidor rejeitou codificacao UTF-8.");
}
PostgreSQLDatabase::~PostgreSQLDatabase() = default;
Value PostgreSQLDatabase::capabilities() const {
  auto out = std::make_shared<Object>();
  for (const auto name : {"transactions", "parameters", "changes", "blob"})
    out->definir(name, Value::fromBoolean(true));
  out->definir("lastId", Value::fromBoolean(false));
  out->definir("placeholder", Value::fromString("? or $n"));
  return Value::fromOwnedObject(out);
}
Value PostgreSQLDatabase::execute(const std::string &sql,
                                  const std::vector<Value> &args) {
  auto *result = impl->perform(sql, args);
  impl->clear(result);
  return Value::fromNumber(impl->changed);
}
Value PostgreSQLDatabase::query(const std::string &sql,
                                const std::vector<Value> &args, bool one) {
  auto *raw = impl->perform(sql, args);
  std::unique_ptr<PGresult, decltype(impl->clear)> result(raw, impl->clear);
  auto list = std::make_shared<List>();
  for (int row = 0; row < impl->rows(raw); ++row) {
    auto object = std::make_shared<Object>();
    for (int col = 0; col < impl->columns(raw); ++col)
      object->definir(impl->fieldName(raw, col), impl->value(raw, row, col));
    if (one)
      return Value::fromOwnedObject(object);
    list->adicionar(Value::fromOwnedObject(object));
  }
  return one ? Value::null() : Value::fromOwnedLista(list);
}
void PostgreSQLDatabase::begin() { execute("BEGIN", {}); }
void PostgreSQLDatabase::commit() { execute("COMMIT", {}); }
void PostgreSQLDatabase::rollback() { execute("ROLLBACK", {}); }
void PostgreSQLDatabase::close() {
  if (impl->connection) {
    impl->finish(impl->connection);
    impl->connection = nullptr;
  }
}
Value PostgreSQLDatabase::lastId() {
  throw JLRuntimeError(
      JLErrorCode::DRIVER_INCOMPATIBLE,
      "PostgreSQL usa INSERT ... RETURNING; lastId nao e portavel.",
      "database.lastId", {}, {}, {}, {},
      "Use db.queryOne(\"INSERT ... RETURNING id\", parametros).");
}
Value PostgreSQLDatabase::changes() {
  if (!impl->connection)
    sqlError("Conexao PostgreSQL fechada.");
  return Value::fromNumber(impl->changed);
}
