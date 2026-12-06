#include "std/database/sqlite_database.hpp"
#include "std/database/sql_integer.hpp"

#include "runtime/core/byte_buffer.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include "sqlite3.h"
#include "std/common/module_utils.hpp"

#include <cmath>
#include <limits>
#include <memory>
#include <stdexcept>

namespace {
struct StatementDeleter {
  void operator()(sqlite3_stmt *statement) const {
    if (statement)
      sqlite3_finalize(statement);
  }
};
using Statement = std::unique_ptr<sqlite3_stmt, StatementDeleter>;

Value coluna(sqlite3_stmt *statement, int indice) {
  switch (sqlite3_column_type(statement, indice)) {
  case SQLITE_INTEGER:
    return sqlInteger(sqlite3_column_int64(statement, indice));
  case SQLITE_FLOAT:
    return Value::fromNumber(sqlite3_column_double(statement, indice));
  case SQLITE_TEXT: {
    const auto *texto = sqlite3_column_text(statement, indice);
    const int tamanho = sqlite3_column_bytes(statement, indice);
    return Value::fromString(
        texto ? std::string(reinterpret_cast<const char *>(texto), tamanho)
              : "");
  }
  case SQLITE_BLOB: {
    const auto *dados = static_cast<const std::uint8_t *>(
        sqlite3_column_blob(statement, indice));
    const int tamanho = sqlite3_column_bytes(statement, indice);
    return Value::fromBytes(
        dados ? std::vector<std::uint8_t>(dados, dados + tamanho)
              : std::vector<std::uint8_t>{});
  }
  default:
    return Value::null();
  }
}
} // namespace

SQLiteDatabase::SQLiteDatabase(const std::string &caminho) {
  const int codigo = sqlite3_open_v2(
      caminho.c_str(), &banco,
      SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
      nullptr);
  if (codigo != SQLITE_OK) {
    const std::string erro =
        banco ? sqlite3_errmsg(banco) : "falha desconhecida";
    if (banco)
      sqlite3_close_v2(banco);
    banco = nullptr;
    throw JLRuntimeError(JLErrorCode::DATABASE,
                         "#database.sqlite não conseguiu abrir '" + caminho +
                             "': " + erro,
                         "database.sqlite");
  }
  sqlite3_busy_timeout(banco, 5000);
}

SQLiteDatabase::~SQLiteDatabase() { close(); }

Value SQLiteDatabase::capabilities() const {
  auto result = std::make_shared<Object>();
  for (const auto name :
       {"transactions", "parameters", "lastId", "changes", "blob"})
    result->definir(name, Value::fromBoolean(true));
  result->definir("placeholder", Value::fromString("?"));
  return Value::fromOwnedObject(result);
}

void SQLiteDatabase::garantirAberto(const std::string &metodo) const {
  if (!banco)
    throw JLRuntimeError(JLErrorCode::DATABASE,
                         "#database: banco fechado ao chamar " + metodo + "().",
                         "database." + metodo);
}

sqlite3_stmt *SQLiteDatabase::preparar(const std::string &sql) const {
  if (sql.size() > 16U * 1024 * 1024)
    throw JLRuntimeError(JLErrorCode::ARGUMENT, "SQL excede 16 MiB.",
                         "database.sql");
  sqlite3_stmt *statement = nullptr;
  const char *tail = nullptr;
  const int codigo = sqlite3_prepare_v2(
      banco, sql.c_str(), static_cast<int>(sql.size()), &statement, &tail);
  if (codigo != SQLITE_OK)
    throw JLRuntimeError(
        JLErrorCode::DATABASE,
        "#database: SQL inválido: " +
            std::string(sqlite3_errstr(sqlite3_extended_errcode(banco))),
        "database.sql");
  if (!statement)
    throw JLRuntimeError(JLErrorCode::ARGUMENT, "SQL vazio.", "database.query");
  if (tail && *tail) {
    sqlite3_stmt *extra = nullptr;
    const auto next = sqlite3_prepare_v2(banco, tail, -1, &extra, nullptr);
    if (extra || next != SQLITE_OK) {
      sqlite3_finalize(extra);
      sqlite3_finalize(statement);
      throw JLRuntimeError(JLErrorCode::ARGUMENT,
                           "Execute um comando SQL por chamada.",
                           "database.query");
    }
  }
  return statement;
}

void SQLiteDatabase::vincular(sqlite3_stmt *statement,
                              const std::vector<Value> &parametros) const {
  const int esperados = sqlite3_bind_parameter_count(statement);
  if (parametros.size() > 65535 ||
      esperados != static_cast<int>(parametros.size()))
    throw JLRuntimeError(JLErrorCode::ARGUMENT,
                         "ArgumentError: SQL espera " +
                             std::to_string(esperados) +
                             " parâmetro(s), mas recebeu " +
                             std::to_string(parametros.size()) + ".",
                         "database.bind");
  for (int i = 0; i < esperados; ++i) {
    const Value &valor = parametros[static_cast<std::size_t>(i)];
    int codigo = SQLITE_MISMATCH;
    switch (valor.tipo) {
    case ValueType::NULL_VALUE:
      codigo = sqlite3_bind_null(statement, i + 1);
      break;
    case ValueType::NUMBER:
      if (!std::isfinite(valor.numero))
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "Parametro SQL nao finito.",
                             "database.bind");
      if (std::floor(valor.numero) == valor.numero &&
          valor.numero >= -9223372036854775808.0 &&
          valor.numero < 9223372036854775808.0 &&
          std::abs(valor.numero) > 9007199254740991.0)
        throw JLRuntimeError(JLErrorCode::ARGUMENT,
                             "SqlPrecisionError: use database.int64(texto) "
                             "para inteiros grandes.",
                             "database.bind");
      codigo =
          std::floor(valor.numero) == valor.numero &&
                  valor.numero >= -9223372036854775808.0 &&
                  valor.numero < 9223372036854775808.0
              ? sqlite3_bind_int64(statement, i + 1,
                                   static_cast<sqlite3_int64>(valor.numero))
              : sqlite3_bind_double(statement, i + 1, valor.numero);
      break;
    case ValueType::BOOLEAN:
      codigo = sqlite3_bind_int(statement, i + 1, valor.booleano ? 1 : 0);
      break;
    case ValueType::DURATION:
      codigo = sqlite3_bind_int64(statement, i + 1, valor.duracaoMs);
      break;
    case ValueType::STRING:
      codigo = sqlite3_bind_text64(statement, i + 1, valor.texto.data(),
                                   valor.texto.size(), SQLITE_TRANSIENT,
                                   SQLITE_UTF8);
      break;
    case ValueType::NATIVE_OBJECT: {
      const auto integer = std::dynamic_pointer_cast<SqlInteger>(valor.nativo);
      if (!integer)
        throw JLRuntimeError(JLErrorCode::ARGUMENT,
                             "Tipo SQL nativo nao suportado.", "database.bind");
      codigo = sqlite3_bind_int64(statement, i + 1, integer->value);
      break;
    }
    case ValueType::BYTES: {
      if (!valor.bytes)
        throw JLRuntimeError(JLErrorCode::DATABASE, "Buffer BLOB invalido.",
                             "database.bind");
      const auto &dados = valor.bytes->data();
      // Non-null pointer for zero bytes preserves BLOB, not SQL NULL.
      static const std::uint8_t empty = 0;
      codigo = sqlite3_bind_blob64(statement, i + 1,
                                   dados.empty() ? &empty : dados.data(),
                                   dados.size(), SQLITE_TRANSIENT);
      break;
    }
    default:
      throw JLRuntimeError(
          JLErrorCode::ARGUMENT,
          "ArgumentError: tipo não suportado no parâmetro SQL " +
              std::to_string(i + 1) + ".",
          "database.bind");
    }
    if (codigo != SQLITE_OK)
      throw JLRuntimeError(
          JLErrorCode::DATABASE,
          "#database falhou ao vincular parâmetro SQL: " +
              std::string(sqlite3_errstr(sqlite3_extended_errcode(banco))),
          "database.bind");
  }
}

Value SQLiteDatabase::execute(const std::string &sql,
                              const std::vector<Value> &parameters) {
  garantirAberto("execute");
  Statement statement(preparar(sql));
  vincular(statement.get(), parameters);
  int codigo;
  while ((codigo = sqlite3_step(statement.get())) == SQLITE_ROW) {
  }
  if (codigo != SQLITE_DONE)
    throw JLRuntimeError(
        JLErrorCode::DATABASE,
        "#database.executar falhou: " +
            std::string(sqlite3_errstr(sqlite3_extended_errcode(banco))),
        "database.execute");
  return Value::fromNumber(sqlite3_changes(banco));
}

Value SQLiteDatabase::query(const std::string &sql,
                            const std::vector<Value> &parameters,
                            bool apenasUm) {
  garantirAberto("query");
  Statement statement(preparar(sql));
  vincular(statement.get(), parameters);
  auto linhas = std::make_shared<List>();
  int codigo = SQLITE_ROW;
  while ((codigo = sqlite3_step(statement.get())) == SQLITE_ROW) {
    auto linha = std::make_shared<Object>();
    for (int i = 0; i < sqlite3_column_count(statement.get()); ++i)
      linha->definir(sqlite3_column_name(statement.get(), i),
                     coluna(statement.get(), i));
    if (apenasUm)
      return Value::fromOwnedObject(linha);
    linhas->adicionar(Value::fromOwnedObject(linha));
  }
  if (codigo != SQLITE_DONE)
    throw JLRuntimeError(
        JLErrorCode::DATABASE,
        "#database.buscar falhou: " +
            std::string(sqlite3_errstr(sqlite3_extended_errcode(banco))),
        "database.query");
  return apenasUm ? Value::null() : Value::fromOwnedLista(linhas);
}

Value SQLiteDatabase::comandoTransacao(const char *sql,
                                       const std::string &metodo) {
  char *mensagem = nullptr;
  const int codigo = sqlite3_exec(banco, sql, nullptr, nullptr, &mensagem);
  const std::string erro = mensagem ? mensagem : "";
  sqlite3_free(mensagem);
  if (codigo != SQLITE_OK)
    throw JLRuntimeError(JLErrorCode::DATABASE,
                         "#database." + metodo + " falhou: " + erro,
                         "database." + metodo);
  return Value::fromBoolean(true);
}

void SQLiteDatabase::close() {
  if (!banco)
    return;
  sqlite3_close_v2(banco);
  banco = nullptr;
}

void SQLiteDatabase::begin() {
  garantirAberto("begin");
  comandoTransacao("BEGIN IMMEDIATE", "begin");
}
void SQLiteDatabase::commit() {
  garantirAberto("commit");
  comandoTransacao("COMMIT", "commit");
}
void SQLiteDatabase::rollback() {
  garantirAberto("rollback");
  comandoTransacao("ROLLBACK", "rollback");
}
Value SQLiteDatabase::lastId() {
  garantirAberto("lastId");
  return sqlInteger(sqlite3_last_insert_rowid(banco));
}
Value SQLiteDatabase::changes() {
  garantirAberto("changes");
  return Value::fromNumber(sqlite3_changes(banco));
}
