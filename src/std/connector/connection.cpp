#include "std/connector/connection.hpp"

#include "runtime/core/list.hpp"
#include "runtime/core/value.hpp"

#include <stdexcept>
#include <unordered_set>

std::string nomeTransporte(ConnectionTransport transporte)
{
    switch (transporte)
    {
    case ConnectionTransport::TCP:
        return "tcp";
    case ConnectionTransport::ADB:
        return "adb";
    case ConnectionTransport::USB:
        return "usb";
    case ConnectionTransport::BLUETOOTH:
        return "bluetooth";
    }
    return "desconhecido";
}

std::string nomeEstado(ConnectionState estado)
{
    switch (estado)
    {
    case ConnectionState::CONNECTED:
        return "conectado";
    case ConnectionState::DISCONNECTED:
        return "desconectado";
    case ConnectionState::UNAUTHORIZED:
        return "nao_autorizado";
    case ConnectionState::OFFLINE:
        return "offline";
    case ConnectionState::TIMEOUT:
        return "timeout";
    case ConnectionState::UNAVAILABLE:
        return "indisponivel";
    case ConnectionState::ERROR:
        return "erro";
    case ConnectionState::UNSUPPORTED:
        return "recurso_nao_suportado";
    case ConnectionState::CLOSED:
        return "encerrado";
    }
    return "erro";
}

std::string nomeEstadoIngles(ConnectionState estado)
{
    switch (estado)
    {
    case ConnectionState::CONNECTED: return "connected";
    case ConnectionState::DISCONNECTED: return "disconnected";
    case ConnectionState::UNAUTHORIZED: return "unauthorized";
    case ConnectionState::OFFLINE: return "offline";
    case ConnectionState::TIMEOUT: return "timeout";
    case ConnectionState::UNAVAILABLE: return "unavailable";
    case ConnectionState::ERROR: return "error";
    case ConnectionState::UNSUPPORTED: return "unsupported";
    case ConnectionState::CLOSED: return "closed";
    }
    return "error";
}

Connection::Connection(
    ConnectionTransport transporte,
    ConnectionState estado,
    std::string endereco,
    std::string identificador,
    std::uint32_t timeout,
    std::unordered_map<std::string, std::string> metadata,
    std::vector<std::string> capacidades,
    std::shared_ptr<AdbAdapter> adb,
    StateProbe probe,
    std::uint16_t porta,
    DisconnectAction disconnectAction)
    : NativeObject("connection"), transporteValor(transporte), estadoValor(estado),
      enderecoValor(std::move(endereco)), identificadorValor(std::move(identificador)),
      timeoutMs(timeout), metadataValor(std::move(metadata)),
      capacidadesValor(std::move(capacidades)), adbValor(std::move(adb)),
      probeEstado(std::move(probe)), portaValor(porta),
      acaoDesconectar(std::move(disconnectAction))
{
}

ConnectionTransport Connection::transporte() const { return transporteValor; }
const std::string &Connection::enderecoAtual() const { return enderecoValor; }
const std::string &Connection::identificadorAtual() const { return identificadorValor; }
std::uint32_t Connection::timeout() const { return timeoutMs; }
std::uint16_t Connection::portaAtual() const { return portaValor; }
bool Connection::encerrada() const { return estadoValor == ConnectionState::CLOSED; }
const std::unordered_map<std::string, std::string> &Connection::metadata() const { return metadataValor; }
std::shared_ptr<AdbAdapter> Connection::adb() const { return adbValor; }

ConnectionState Connection::estadoAtual()
{
    if (encerrada())
        return ConnectionState::CLOSED;
    if (probeEstado)
        estadoValor = probeEstado();
    return estadoValor;
}

bool Connection::conectado()
{
    return estadoAtual() == ConnectionState::CONNECTED;
}

const std::vector<std::string> &Connection::capacidadesAtuais()
{
    static const std::vector<std::string> vazia;
    return conectado() ? capacidadesValor : vazia;
}

void Connection::fechar()
{
    if (acaoDesconectar)
    {
        acaoDesconectar();
        acaoDesconectar = {};
    }
    estadoValor = ConnectionState::CLOSED;
    probeEstado = {};
}

void Connection::desconectar()
{
    if (acaoDesconectar)
    {
        acaoDesconectar();
        acaoDesconectar = {};
    }
    estadoValor = ConnectionState::DISCONNECTED;
    probeEstado = {};
}

bool Connection::possuiMetodo(const std::string &nome) const
{
    static const std::unordered_set<std::string> metodos = {
        "tipo", "type", "estado", "state", "conectado", "connected",
        "endereco", "address", "identificador", "identifier",
        "porta", "port", "capacidades", "capabilities", "erro", "error",
        "desconectar", "disconnect", "fechar", "close"};
    return metodos.count(nome) != 0;
}

Value Connection::executarMetodo(const std::string &nome, const std::vector<Value> &argumentos)
{
    if (!argumentos.empty())
        throw std::runtime_error("O método de conexão '" + nome + "' não recebe argumentos.");
    if (nome == "tipo" || nome == "type")
        return Value::fromString(nomeTransporte(transporteValor));
    if (nome == "estado")
        return Value::fromString(nomeEstado(estadoAtual()));
    if (nome == "state")
        return Value::fromString(nomeEstadoIngles(estadoAtual()));
    if (nome == "conectado" || nome == "connected")
        return Value::fromBoolean(conectado());
    if (nome == "endereco" || nome == "address")
        return Value::fromString(enderecoValor);
    if (nome == "identificador" || nome == "identifier")
        return Value::fromString(identificadorValor);
    if (nome == "porta" || nome == "port")
        return Value::fromNumber(portaValor);
    if (nome == "erro" || nome == "error")
    {
        const auto erro = metadataValor.find("erro");
        if (erro != metadataValor.end() && !erro->second.empty())
            return Value::fromString(erro->second);
        const auto motivo = metadataValor.find("motivo");
        return motivo != metadataValor.end() && !motivo->second.empty()
                   ? Value::fromString(motivo->second)
                   : Value::null();
    }
    if (nome == "fechar" || nome == "close")
    {
        fechar();
        return Value::null();
    }
    if (nome == "desconectar" || nome == "disconnect")
    {
        desconectar();
        return Value::null();
    }
    if (nome == "capacidades" || nome == "capabilities")
    {
        auto *lista = new List();
        for (const auto &capacidade : capacidadesAtuais())
            lista->adicionar(Value::fromString(capacidade));
        return Value::fromLista(lista);
    }
    throw std::runtime_error("Método de conexão não suportado: " + nome + ".");
}
