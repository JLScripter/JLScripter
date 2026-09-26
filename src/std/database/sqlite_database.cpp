#include "sqlite_database.hpp"

#include "../common/module_utils.hpp"
#include "../../runtime/list.hpp"
#include "../../runtime/object.hpp"
#include "sqlite3.h"

#include <cmath>
#include <memory>
#include <stdexcept>

namespace
{
struct StatementDeleter
{
    void operator()(sqlite3_stmt *statement) const { if (statement) sqlite3_finalize(statement); }
};
using Statement = std::unique_ptr<sqlite3_stmt, StatementDeleter>;

Value coluna(sqlite3_stmt *statement, int indice)
{
    switch (sqlite3_column_type(statement, indice))
    {
    case SQLITE_INTEGER: return Value::fromNumber(static_cast<double>(sqlite3_column_int64(statement, indice)));
    case SQLITE_FLOAT: return Value::fromNumber(sqlite3_column_double(statement, indice));
    case SQLITE_TEXT:
    {
        const auto *texto = sqlite3_column_text(statement, indice);
        return Value::fromString(texto ? reinterpret_cast<const char *>(texto) : "");
    }
    case SQLITE_BLOB:
    {
        const char *dados = static_cast<const char *>(sqlite3_column_blob(statement, indice));
        const int tamanho = sqlite3_column_bytes(statement, indice);
        return Value::fromString(dados ? std::string(dados, dados + tamanho) : "");
    }
    default: return Value::null();
    }
}
}

SQLiteDatabase::SQLiteDatabase(const std::string &caminho)
    : NativeObject("database.sqlite")
{
    const int codigo = sqlite3_open_v2(caminho.c_str(), &banco,
                                       SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
                                       nullptr);
    if (codigo != SQLITE_OK)
    {
        const std::string erro = banco ? sqlite3_errmsg(banco) : "falha desconhecida";
        if (banco) sqlite3_close_v2(banco);
        banco = nullptr;
        throw std::runtime_error("#database.sqlite não conseguiu abrir '" + caminho + "': " + erro);
    }
    sqlite3_busy_timeout(banco, 5000);
}

SQLiteDatabase::~SQLiteDatabase()
{
    fechar();
}

bool SQLiteDatabase::possuiMetodo(const std::string &nome) const
{
    return nome == "executar" || nome == "buscar" || nome == "buscarUm" || nome == "fechar" ||
           nome == "iniciar" || nome == "confirmar" || nome == "cancelar" ||
           nome == "ultimoId" || nome == "alterados";
}

void SQLiteDatabase::garantirAberto(const std::string &metodo) const
{
    if (!banco) throw std::runtime_error("#database: banco fechado ao chamar " + metodo + "().");
}

sqlite3_stmt *SQLiteDatabase::preparar(const std::string &sql) const
{
    sqlite3_stmt *statement = nullptr;
    const int codigo = sqlite3_prepare_v2(banco, sql.c_str(), static_cast<int>(sql.size()), &statement, nullptr);
    if (codigo != SQLITE_OK)
        throw std::runtime_error("#database: SQL inválido: " + std::string(sqlite3_errmsg(banco)));
    return statement;
}

void SQLiteDatabase::vincular(sqlite3_stmt *statement, const Value &parametros) const
{
    if (parametros.tipo == ValueType::NULL_VALUE) return;
    if (parametros.tipo != ValueType::LISTA || !parametros.lista)
        throw std::runtime_error("ArgumentError: parâmetros SQL devem ser uma lista.");
    const int esperados = sqlite3_bind_parameter_count(statement);
    if (esperados != static_cast<int>(parametros.lista->valores.size()))
        throw std::runtime_error("ArgumentError: SQL espera " + std::to_string(esperados) +
                                 " parâmetro(s), mas recebeu " +
                                 std::to_string(parametros.lista->valores.size()) + ".");
    for (int i = 0; i < esperados; ++i)
    {
        const Value &valor = parametros.lista->valores[static_cast<std::size_t>(i)];
        int codigo = SQLITE_MISMATCH;
        switch (valor.tipo)
        {
        case ValueType::NULL_VALUE: codigo = sqlite3_bind_null(statement, i + 1); break;
        case ValueType::NUMBER:
            codigo = std::floor(valor.numero) == valor.numero
                         ? sqlite3_bind_int64(statement, i + 1, static_cast<sqlite3_int64>(valor.numero))
                         : sqlite3_bind_double(statement, i + 1, valor.numero);
            break;
        case ValueType::BOOLEAN: codigo = sqlite3_bind_int(statement, i + 1, valor.booleano ? 1 : 0); break;
        case ValueType::DURATION: codigo = sqlite3_bind_int64(statement, i + 1, valor.duracaoMs); break;
        case ValueType::STRING:
            codigo = sqlite3_bind_text(statement, i + 1, valor.texto.data(),
                                       static_cast<int>(valor.texto.size()), SQLITE_TRANSIENT);
            break;
        default:
            throw std::runtime_error("ArgumentError: tipo não suportado no parâmetro SQL " + std::to_string(i + 1) + ".");
        }
        if (codigo != SQLITE_OK)
            throw std::runtime_error("#database falhou ao vincular parâmetro SQL: " + std::string(sqlite3_errmsg(banco)));
    }
}

Value SQLiteDatabase::executar(const std::vector<Value> &argumentos)
{
    ModuleUtils::quantidade(argumentos, 1, 2, "database.executar");
    const std::string sql = ModuleUtils::texto(argumentos, 0, "database.executar");
    Statement statement(preparar(sql));
    vincular(statement.get(), argumentos.size() == 2 ? argumentos[1] : Value::null());
    int codigo;
    while ((codigo = sqlite3_step(statement.get())) == SQLITE_ROW) {}
    if (codigo != SQLITE_DONE)
        throw std::runtime_error("#database.executar falhou: " + std::string(sqlite3_errmsg(banco)));
    return Value::fromNumber(sqlite3_changes(banco));
}

Value SQLiteDatabase::buscar(const std::vector<Value> &argumentos, bool apenasUm)
{
    ModuleUtils::quantidade(argumentos, 1, 2, apenasUm ? "database.buscarUm" : "database.buscar");
    Statement statement(preparar(ModuleUtils::texto(argumentos, 0, "database.buscar")));
    vincular(statement.get(), argumentos.size() == 2 ? argumentos[1] : Value::null());
    auto *linhas = new List();
    int codigo = SQLITE_ROW;
    while ((codigo = sqlite3_step(statement.get())) == SQLITE_ROW)
    {
        auto *linha = new Object();
        for (int i = 0; i < sqlite3_column_count(statement.get()); ++i)
            linha->definir(sqlite3_column_name(statement.get(), i), coluna(statement.get(), i));
        if (apenasUm) return Value::fromObject(linha);
        linhas->adicionar(Value::fromObject(linha));
    }
    if (codigo != SQLITE_DONE)
        throw std::runtime_error("#database.buscar falhou: " + std::string(sqlite3_errmsg(banco)));
    return apenasUm ? Value::null() : Value::fromLista(linhas);
}

Value SQLiteDatabase::comandoTransacao(const char *sql, const std::string &metodo)
{
    char *mensagem = nullptr;
    const int codigo = sqlite3_exec(banco, sql, nullptr, nullptr, &mensagem);
    const std::string erro = mensagem ? mensagem : "";
    sqlite3_free(mensagem);
    if (codigo != SQLITE_OK) throw std::runtime_error("#database." + metodo + " falhou: " + erro);
    return Value::fromBoolean(true);
}

void SQLiteDatabase::fechar()
{
    if (!banco) return;
    sqlite3_close_v2(banco);
    banco = nullptr;
}

Value SQLiteDatabase::executarMetodo(const std::string &nome, const std::vector<Value> &argumentos)
{
    std::lock_guard<std::mutex> trava(mutex);
    if (nome == "fechar")
    {
        ModuleUtils::quantidade(argumentos, 0, 0, "database.fechar");
        fechar();
        return Value::null();
    }
    garantirAberto(nome);
    if (nome == "executar") return executar(argumentos);
    if (nome == "buscar") return buscar(argumentos, false);
    if (nome == "buscarUm") return buscar(argumentos, true);
    if (nome == "iniciar") { ModuleUtils::quantidade(argumentos, 0, 0, "database.iniciar"); return comandoTransacao("BEGIN IMMEDIATE", nome); }
    if (nome == "confirmar") { ModuleUtils::quantidade(argumentos, 0, 0, "database.confirmar"); return comandoTransacao("COMMIT", nome); }
    if (nome == "cancelar") { ModuleUtils::quantidade(argumentos, 0, 0, "database.cancelar"); return comandoTransacao("ROLLBACK", nome); }
    if (nome == "ultimoId") { ModuleUtils::quantidade(argumentos, 0, 0, "database.ultimoId"); return Value::fromNumber(static_cast<double>(sqlite3_last_insert_rowid(banco))); }
    if (nome == "alterados") { ModuleUtils::quantidade(argumentos, 0, 0, "database.alterados"); return Value::fromNumber(sqlite3_changes(banco)); }
    return NativeObject::executarMetodo(nome, argumentos);
}
