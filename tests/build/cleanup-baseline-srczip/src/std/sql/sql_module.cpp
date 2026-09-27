#include "sql_module.hpp"

#include "../../runtime/object.hpp"

#include <algorithm>
#include <cctype>
#include <stdexcept>

namespace
{
    std::string escapar(std::string valor)
    {
        size_t posicao = 0;
        while ((posicao = valor.find('\'', posicao)) != std::string::npos)
        {
            valor.replace(posicao, 1, "''");
            posicao += 2;
        }
        return valor;
    }

    std::string literal(const Value &valor)
    {
        if (valor.tipo == ValueType::STRING)
            return "'" + escapar(valor.texto) + "'";
        if (valor.tipo == ValueType::NULL_VALUE)
            return "NULL";
        return valor.toString();
    }

    std::unordered_map<std::string, std::string> lerConfiguracao(const Value &valor)
    {
        if (valor.tipo != ValueType::OBJECT || !valor.objeto)
            throw std::runtime_error("sql.conectar espera um objeto de configuracao.");
        std::unordered_map<std::string, std::string> resultado;
        for (const auto &[chave, item] : valor.objeto->itens())
            resultado[chave] = item.toString();
        if (!resultado.count("tipo"))
            throw std::runtime_error("A configuracao SQL precisa informar o campo 'tipo'.");
        return resultado;
    }

    Value status(const std::shared_ptr<SqlDatabase> &banco)
    {
        auto *objeto = new Object();
        objeto->definir("tipo", Value::fromString(banco->tipo()));
        objeto->definir("conectado", Value::fromBoolean(banco->conectado()));
        objeto->definir("driver", Value::fromString("pendente"));
        return Value::fromObject(objeto);
    }
}

SqlDatabase::SqlDatabase(std::unordered_map<std::string, std::string> configuracao)
    : configuracao(std::move(configuracao))
{
    std::string &tipoBanco = this->configuracao["tipo"];
    std::transform(tipoBanco.begin(), tipoBanco.end(), tipoBanco.begin(), [](unsigned char c)
                   { return static_cast<char>(std::tolower(c)); });
    if (tipoBanco != "mysql" && tipoBanco != "postgresql" && tipoBanco != "mariadb" &&
        tipoBanco != "sqlite" && tipoBanco != "sqlserver" && tipoBanco != "oracle")
        throw std::runtime_error("Tipo SQL nao suportado: " + tipoBanco);
}

const std::string &SqlDatabase::tipo() const { return configuracao.at("tipo"); }
bool SqlDatabase::conectado() const { return ativo; }
void SqlDatabase::desconectar() { ativo = false; }
void SqlDatabase::reconectar() { ativo = true; }
std::string SqlDatabase::sql(const std::string &comando) const
{
    if (!ativo)
        throw std::runtime_error("A conexao SQL esta fechada.");
    throw std::runtime_error("O driver '" + tipo() + "' ainda nao esta vinculado nesta instalacao. SQL gerado: " + comando);
}

SqlTable::SqlTable(std::shared_ptr<SqlDatabase> banco, std::string nome)
    : banco(std::move(banco)), nome(std::move(nome)) {}

Value SqlTable::executar(const std::string &metodo, const std::vector<Value> &argumentos) const
{
    std::string comando;
    if (metodo == "todos" || metodo == "buscar")
        comando = "SELECT * FROM " + nome;
    else if (metodo == "primeiro")
        comando = "SELECT * FROM " + nome + " LIMIT 1";
    else if (metodo == "ultimo")
        comando = "SELECT * FROM " + nome + " ORDER BY id DESC LIMIT 1";
    else if (metodo == "contar" || metodo == "total")
        comando = "SELECT COUNT(*) FROM " + nome;
    else if (metodo == "soma" || metodo == "media" || metodo == "maximo" || metodo == "minimo")
    {
        if (argumentos.empty())
            throw std::runtime_error(metodo + " espera o nome da coluna.");
        const std::string funcao = metodo == "soma" ? "SUM" : metodo == "media" ? "AVG"
                                                          : metodo == "maximo"  ? "MAX"
                                                                                : "MIN";
        comando = "SELECT " + funcao + "(" + argumentos[0].toString() + ") FROM " + nome;
    }
    else if (metodo == "inserir")
    {
        if (argumentos.size() != 1 || argumentos[0].tipo != ValueType::OBJECT || !argumentos[0].objeto)
            throw std::runtime_error("inserir espera um objeto.");
        std::string colunas, valores;
        bool primeiro = true;
        for (const auto &[chave, valor] : argumentos[0].objeto->itens())
        {
            if (!primeiro)
            {
                colunas += ", ";
                valores += ", ";
            }
            colunas += chave;
            valores += literal(valor);
            primeiro = false;
        }
        comando = "INSERT INTO " + nome + " (" + colunas + ") VALUES (" + valores + ")";
    }
    else if (metodo == "deletar" || metodo == "deletarTodos" || metodo == "limpar")
        comando = "DELETE FROM " + nome;
    else if (metodo == "criarIndice")
        comando = "CREATE INDEX";
    else if (metodo == "removerIndice")
        comando = "DROP INDEX";
    else if (metodo == "listarColunas")
        comando = "-- listar colunas de " + nome;
    else
        throw std::runtime_error("Metodo SQL ainda nao possui gerador: " + metodo);
    return Value::fromString(banco->sql(comando));
}

Module *SqlModule::criar()
{
    auto *modulo = new Module("sql");
    modulo->definirNativo("conectar", [](const std::vector<Value> &argumentos)
                          {
        if (argumentos.size() != 1) throw std::runtime_error("sql.conectar espera uma configuracao.");
        auto banco = std::make_shared<SqlDatabase>(lerConfiguracao(argumentos[0]));
        return Value::fromNative(std::make_shared<NativeHandle<SqlDatabase>>("sql_database", banco)); });
    modulo->definirNativo("status", [](const std::vector<Value> &) -> Value
                          { throw std::runtime_error("Use db.status() para consultar uma conexao."); });
    modulo->definirNativo("desconectar", [](const std::vector<Value> &) -> Value
                          { throw std::runtime_error("Use db.desconectar() para fechar uma conexao."); });
    modulo->definirNativo("reconectar", [](const std::vector<Value> &) -> Value
                          { throw std::runtime_error("Use db.reconectar() para reabrir uma conexao."); });
    return modulo;
}
