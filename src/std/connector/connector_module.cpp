#include "std/connector/connector_module.hpp"
#include "diagnostics/runtime_error.hpp"

#include "platform/external_process.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/object.hpp"
#include "runtime/core/value.hpp"
#include "runtime/time/time_runtime.hpp"
#include "std/connector/adb_adapter.hpp"
#include "std/connector/adb_connection.hpp"
#include "std/connector/bluetooth_connection.hpp"
#include "std/connector/connection.hpp"
#include "std/connector/tcp_connection.hpp"
#include "std/connector/usb_connection.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace {
constexpr std::uint32_t timeoutPadrao = 5000;

std::vector<Value> argumentosConector(const CallArguments &argumentos) {
  std::vector<Value> resultado = argumentos.positional;
  const auto aplicar = [&](const char *nome, size_t indice) {
    const auto encontrado = argumentos.named.find(nome);
    if (encontrado == argumentos.named.end())
      return;
    if (resultado.size() <= indice)
      resultado.resize(indice + 1, Value::null());
    resultado[indice] = encontrado->second;
  };

  aplicar("address", 0);
  aplicar("port", 1);

  const auto timeout = argumentos.named.find("timeout");
  if (timeout != argumentos.named.end()) {
    if (resultado.size() < 2 || resultado[0].tipo == ValueType::NULL_VALUE ||
        resultado[1].tipo == ValueType::NULL_VALUE)
      throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                           "ArgumentError: 'address' e 'port' são "
                           "obrigatórios quando 'timeout' é informado.");
    auto opcoes = std::make_shared<Object>();
    opcoes->definir("timeout", timeout->second);
    if (resultado.size() <= 2)
      resultado.resize(3, Value::null());
    resultado[2] = Value::fromOwnedObject(opcoes);
  }
  return resultado;
}

std::string aparar(std::string texto) {
  while (!texto.empty() &&
         std::isspace(static_cast<unsigned char>(texto.back())))
    texto.pop_back();
  size_t inicio = 0;
  while (inicio < texto.size() &&
         std::isspace(static_cast<unsigned char>(texto[inicio])))
    ++inicio;
  return texto.substr(inicio);
}

std::string minusculo(std::string texto) {
  std::transform(texto.begin(), texto.end(), texto.begin(),
                 [](unsigned char caractere) {
                   return static_cast<char>(std::tolower(caractere));
                 });
  return texto;
}

bool serialDeRede(const std::string &serial) {
  return serial.find(':') != std::string::npos || serial.rfind("adb-", 0) == 0;
}

std::uint32_t extrairTimeout(const std::vector<Value> &argumentos,
                             size_t indice) {
  if (argumentos.size() <= indice)
    return timeoutPadrao;
  const Value &opcoes = argumentos[indice];
  if (opcoes.tipo != ValueType::OBJECT || !opcoes.objeto)
    throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                         "As opções da conexão devem ser um objeto, por "
                         "exemplo { timeout: 5 segundos }.");
  if (!opcoes.objeto->existe("timeout"))
    return timeoutPadrao;
  const auto milissegundos = TimeRuntime::extrairDuracao(
      opcoes.objeto->obter("timeout"), "timeout da conexão");
  if (milissegundos <= 0 ||
      milissegundos > std::numeric_limits<std::uint32_t>::max())
    throw JLRuntimeError(
        JLErrorCode::DEVICE_CONNECTION,
        "O timeout da conexão deve estar entre 1 ms e 4294967295 ms.");
  return static_cast<std::uint32_t>(milissegundos);
}

Value dispositivoAdbValor(const AdbDevice &dispositivo) {
  auto objeto = std::make_shared<Object>();
  objeto->definir("id", Value::fromString(dispositivo.serial));
  objeto->definir("identifier", Value::fromString(dispositivo.serial));
  objeto->definir("state", Value::fromString(
                               dispositivo.estado == ConnectionState::CONNECTED
                                   ? "device"
                                   : nomeEstadoIngles(dispositivo.estado)));
  objeto->definir("transport", Value::fromString("adb"));
  for (const auto &campo : {"model", "product", "device"}) {
    const auto encontrado = dispositivo.metadata.find(campo);
    if (encontrado != dispositivo.metadata.end() && !encontrado->second.empty())
      objeto->definir(campo, Value::fromString(encontrado->second));
  }
  return Value::fromOwnedObject(objeto);
}

std::vector<AdbDevice> apenasUsb(const std::vector<AdbDevice> &todos) {
  std::vector<AdbDevice> resultado;
  for (const auto &item : todos)
    if (!serialDeRede(item.serial))
      resultado.push_back(item);
  return resultado;
}

std::shared_ptr<Connection> conexaoUsb(const std::shared_ptr<AdbAdapter> &adb,
                                       const std::vector<Value> &argumentos) {
  if (argumentos.size() > 2)
    throw JLRuntimeError(
        JLErrorCode::DEVICE_CONNECTION,
        "conector.usb() aceita identificador opcional e opções opcionais.");
  const bool possuiSerial =
      !argumentos.empty() && argumentos[0].tipo != ValueType::OBJECT;
  if (!possuiSerial && argumentos.size() > 1)
    throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                         "conector.usb() aceita apenas um objeto de opções "
                         "quando nenhum identificador é informado.");
  if (possuiSerial && argumentos[0].tipo != ValueType::STRING)
    throw JLRuntimeError(
        JLErrorCode::DEVICE_CONNECTION,
        "conector.usb() espera o identificador textual do dispositivo.");
  const std::string solicitado = possuiSerial ? argumentos[0].texto : "";
  if (!solicitado.empty() && !AdbAdapter::identificadorValido(solicitado))
    throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                         "Identificador USB/ADB inválido.");
  const size_t indiceOpcoes = possuiSerial ? 1 : 0;
  const std::uint32_t timeout = extrairTimeout(argumentos, indiceOpcoes);

  if (!adb->disponivel())
    return std::make_shared<UsbConnection>(
        ConnectionState::UNAVAILABLE, solicitado, timeout,
        std::unordered_map<std::string, std::string>{
            {"erro", "adb_indisponivel"}});

  const auto dispositivos = apenasUsb(adb->listar(timeout));
  if (solicitado.empty() && dispositivos.empty())
    return std::make_shared<UsbConnection>(
        ConnectionState::DISCONNECTED, "", timeout,
        std::unordered_map<std::string, std::string>{
            {"erro", "nenhum_dispositivo"}},
        std::vector<std::string>{}, adb);
  if (solicitado.empty() && dispositivos.size() > 1)
    throw JLRuntimeError(
        JLErrorCode::DEVICE_CONNECTION,
        "Vários dispositivos USB/ADB foram encontrados. Informe explicitamente "
        "o identificador retornado por conector.usb.listar().");

  auto encontrado = dispositivos.end();
  if (solicitado.empty())
    encontrado = dispositivos.begin();
  else
    encontrado = std::find_if(
        dispositivos.begin(), dispositivos.end(),
        [&](const AdbDevice &item) { return item.serial == solicitado; });
  if (encontrado == dispositivos.end())
    throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                         "Dispositivo USB/ADB inexistente: " + solicitado +
                             ".");

  const std::string serial = encontrado->serial;
  const auto capacidades = std::vector<std::string>{
      "adb_autorizado", "mobile_android", "informacoes"};
  return std::make_shared<UsbConnection>(
      encontrado->estado, serial, timeout, encontrado->metadata, capacidades,
      adb, [adb, serial, timeout] { return adb->verificar(serial, timeout); });
}

bool ipv4Valido(const std::string &endereco) {
  std::istringstream entrada(endereco);
  std::string parte;
  int quantidade = 0;
  while (std::getline(entrada, parte, '.')) {
    if (++quantidade > 4 || parte.empty() || parte.size() > 3)
      return false;
    if (!std::all_of(parte.begin(), parte.end(),
                     [](unsigned char c) { return std::isdigit(c); }))
      return false;
    if (parte.size() > 1 && parte.front() == '0')
      return false;
    const int valor = std::stoi(parte);
    if (valor < 0 || valor > 255)
      return false;
  }
  return quantidade == 4 && !endereco.empty() && endereco.back() != '.';
}

std::uint16_t extrairPorta(const Value &valor, const std::string &contexto) {
  if (valor.tipo != ValueType::NUMBER || !std::isfinite(valor.numero) ||
      std::floor(valor.numero) != valor.numero || valor.numero < 1 ||
      valor.numero > 65535)
    throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                         contexto + ": use um inteiro entre 1 e 65535.");
  return static_cast<std::uint16_t>(valor.numero);
}

struct Endpoint {
  std::string endereco;
  std::uint16_t porta = 0;
  size_t proximoArgumento = 0;
};

Endpoint extrairEndpointAdb(const std::vector<Value> &argumentos) {
  if (argumentos.empty() || argumentos[0].tipo != ValueType::STRING)
    throw JLRuntimeError(
        JLErrorCode::DEVICE_CONNECTION,
        "connector.adb() espera um endereço IP e uma porta ADB.");
  Endpoint endpoint;
  const std::string informado = argumentos[0].texto;
  const auto separador = informado.rfind(':');
  if (separador != std::string::npos) {
    endpoint.endereco = informado.substr(0, separador);
    const std::string portaTexto = informado.substr(separador + 1);
    if (portaTexto.empty() ||
        !std::all_of(portaTexto.begin(), portaTexto.end(),
                     [](unsigned char c) { return std::isdigit(c); }))
      throw JLRuntimeError(
          JLErrorCode::DEVICE_CONNECTION,
          "Porta ADB inválida: use um inteiro entre 1 e 65535.");
    try {
      const auto porta = std::stoul(portaTexto);
      if (porta < 1 || porta > 65535)
        throw std::out_of_range("porta");
      endpoint.porta = static_cast<std::uint16_t>(porta);
    } catch (...) {
      throw JLRuntimeError(
          JLErrorCode::DEVICE_CONNECTION,
          "Porta ADB inválida: use um inteiro entre 1 e 65535.");
    }
    endpoint.proximoArgumento = 1;
  } else {
    if (argumentos.size() < 2)
      throw JLRuntimeError(
          JLErrorCode::DEVICE_CONNECTION,
          "connector.adb() exige a porta dinâmica informada pelo Android.");
    endpoint.endereco = informado;
    endpoint.porta = extrairPorta(argumentos[1], "Porta ADB inválida");
    endpoint.proximoArgumento = 2;
  }
  if (!ipv4Valido(endpoint.endereco))
    throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                         "Endereço IPv4 inválido: " + endpoint.endereco + ".");
  return endpoint;
}

std::shared_ptr<Connection> conexaoIp(const std::vector<Value> &argumentos) {
  if (argumentos.size() < 2 || argumentos.size() > 3 ||
      argumentos[0].tipo != ValueType::STRING)
    throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                         "connector.ip() espera IP, porta e opções opcionais.");
  const std::string endereco = argumentos[0].texto;
  if (!ipv4Valido(endereco))
    throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                         "Endereço IP inválido: " + endereco + ".");
  const auto porta = extrairPorta(argumentos[1], "Porta TCP inválida");
  const auto timeout = extrairTimeout(argumentos, 2);
  return TcpConnection::conectar(endereco, porta, timeout);
}

std::shared_ptr<Connection> conexaoAdb(const std::shared_ptr<AdbAdapter> &adb,
                                       const std::vector<Value> &argumentos) {
  const Endpoint endpoint = extrairEndpointAdb(argumentos);
  if (argumentos.size() > endpoint.proximoArgumento + 1)
    throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                         "connector.adb() recebeu argumentos demais.");
  const auto timeout = extrairTimeout(argumentos, endpoint.proximoArgumento);
  const std::string alvo =
      endpoint.endereco + ":" + std::to_string(endpoint.porta);
  std::unordered_map<std::string, std::string> metadata;
  ConnectionState estado = ConnectionState::ERROR;
  if (!adb->disponivel()) {
    estado = ConnectionState::UNAVAILABLE;
    metadata["erro"] = "ADB não encontrado. Instale o Android Platform Tools "
                       "ou configure JLS_ADB_PATH.";
  } else {
    // O próprio `adb connect` inicia o daemon quando necessário. Um
    // preflight separado com `adb version` duplicava processos e podia
    // consumir todo o timeout antes da tentativa real.
    const auto tentativa =
        adb->conectarIp(endpoint.endereco, endpoint.porta, timeout);
    const std::string mensagem =
        aparar(tentativa.stdoutText + " " + tentativa.stderrText + " " +
               tentativa.erro);
    const std::string normalizada = minusculo(mensagem);
    if (tentativa.timedOut)
      estado = ConnectionState::TIMEOUT;
    else if (!tentativa.iniciado || tentativa.exitCode != 0 ||
             normalizada.find("cannot connect") != std::string::npos ||
             normalizada.find("failed to connect") != std::string::npos ||
             normalizada.find("refused") != std::string::npos ||
             normalizada.find("10061") != std::string::npos)
      estado = ConnectionState::ERROR;
    else
      estado = adb->verificar(alvo, timeout);

    // O servidor ADB pode manter uma entrada de transporte mesmo
    // depois que a porta dinâmica do Android fecha. Se connect
    // falhar, preserve o estado real conhecido (offline,
    // unauthorized ou connected) em vez de mascará-lo como um
    // timeout genérico.
    if (estado == ConnectionState::TIMEOUT ||
        estado == ConnectionState::ERROR) {
      const auto estadoRegistrado =
          adb->verificar(alvo, std::min<std::uint32_t>(timeout, 1000));
      if (estadoRegistrado == ConnectionState::CONNECTED ||
          estadoRegistrado == ConnectionState::UNAUTHORIZED ||
          estadoRegistrado == ConnectionState::OFFLINE)
        estado = estadoRegistrado;
    }
    if (estado != ConnectionState::CONNECTED) {
      const bool recusada =
          normalizada.find("cannot connect") != std::string::npos ||
          normalizada.find("failed to connect") != std::string::npos ||
          normalizada.find("refused") != std::string::npos ||
          normalizada.find("10061") != std::string::npos ||
          normalizada.find("recusou") != std::string::npos;
      if (recusada)
        metadata["erro"] =
            "A porta ADB " + std::to_string(endpoint.porta) +
            " recusou a conexão em " + endpoint.endereco +
            ". Abra a Depuração sem fio no Android e use a porta atual exibida "
            "em 'Endereço IP e porta' (não a porta de pareamento).";
      else
        metadata["erro"] = mensagem.empty()
                               ? "ADB não confirmou a conexão com " + alvo + "."
                               : mensagem;
    }
  }
  const auto capacidades = std::vector<std::string>{
      "adb_autorizado", "mobile_android", "informacoes"};
  Connection::StateProbe probe;
  Connection::DisconnectAction desconectar;
  if (adb->disponivel() && (estado == ConnectionState::CONNECTED ||
                            estado == ConnectionState::UNAUTHORIZED ||
                            estado == ConnectionState::OFFLINE)) {
    probe = [adb, alvo, timeout] { return adb->verificar(alvo, timeout); };
    desconectar = [adb, alvo, timeout] {
      const auto resultado = adb->desconectar(alvo, timeout);
      if (!resultado.iniciado || resultado.timedOut || resultado.exitCode != 0)
        throw JLRuntimeError(
            JLErrorCode::DEVICE_CONNECTION,
            "Falha ao desconectar ADB: " +
                aparar(resultado.stderrText + " " + resultado.erro));
    };
  }
  return std::make_shared<AdbConnection>(
      estado, endpoint.endereco, endpoint.porta, timeout, std::move(metadata),
      capacidades, adb, std::move(probe), std::move(desconectar));
}

Value parearIpValor(const std::shared_ptr<AdbAdapter> &adb,
                    const std::vector<Value> &argumentos, bool ingles) {
  if (argumentos.size() < 2 || argumentos.size() > 4 ||
      argumentos[0].tipo != ValueType::STRING)
    throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                         "connector.adbPair() espera IP, porta de "
                         "pareamento e código, ou 'IP:porta' e código.");
  std::string endereco = argumentos[0].texto;
  std::uint16_t porta = 0;
  size_t indiceCodigo = 0;
  const auto separador = endereco.rfind(':');
  if (separador != std::string::npos) {
    const std::string portaTexto = endereco.substr(separador + 1);
    const std::string somenteIp = endereco.substr(0, separador);
    if (!ipv4Valido(somenteIp) || portaTexto.empty() ||
        !std::all_of(portaTexto.begin(), portaTexto.end(),
                     [](unsigned char c) { return std::isdigit(c); }))
      throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                           "Endereço de pareamento ADB inválido.");
    try {
      const auto portaLonga = std::stoul(portaTexto);
      if (portaLonga < 1 || portaLonga > 65535)
        throw std::out_of_range("porta");
      porta = static_cast<std::uint16_t>(portaLonga);
    } catch (...) {
      throw JLRuntimeError(
          JLErrorCode::DEVICE_CONNECTION,
          "Porta de pareamento inválida: use um inteiro entre 1 e 65535.");
    }
    endereco = somenteIp;
    indiceCodigo = 1;
  } else {
    if (!ipv4Valido(endereco) || argumentos.size() < 3)
      throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                           "connector.adbPair() exige IP, porta dinâmica e "
                           "código de 6 dígitos.");
    porta = extrairPorta(argumentos[1], "Porta de pareamento inválida");
    indiceCodigo = 2;
  }
  if (argumentos.size() > indiceCodigo + 2)
    throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                         "connector.adbPair() recebeu argumentos demais.");

  std::string codigo;
  if (argumentos[indiceCodigo].tipo == ValueType::STRING)
    codigo = argumentos[indiceCodigo].texto;
  else if (argumentos[indiceCodigo].tipo == ValueType::NUMBER &&
           std::isfinite(argumentos[indiceCodigo].numero) &&
           std::floor(argumentos[indiceCodigo].numero) ==
               argumentos[indiceCodigo].numero &&
           argumentos[indiceCodigo].numero >= 100000 &&
           argumentos[indiceCodigo].numero <= 999999)
    codigo =
        std::to_string(static_cast<long long>(argumentos[indiceCodigo].numero));
  if (codigo.size() != 6 ||
      !std::all_of(codigo.begin(), codigo.end(), [](unsigned char caractere) {
        return std::isdigit(caractere);
      }))
    throw JLRuntimeError(
        JLErrorCode::DEVICE_CONNECTION,
        "O código de pareamento ADB deve conter exatamente 6 dígitos.");
  if (!adb->disponivel())
    throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                         "ADB indisponível para pareamento por IP.");

  const std::uint32_t timeout = extrairTimeout(argumentos, indiceCodigo + 1);
  const auto resultado = adb->parearIp(endereco, porta, codigo, timeout);
  const std::string mensagem = aparar(
      resultado.stdoutText + " " + resultado.stderrText + " " + resultado.erro);
  const std::string normalizada = minusculo(mensagem);
  if (resultado.timedOut)
    throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                         "Timeout ao parear o Android por IP.");
  if (!resultado.iniciado || resultado.exitCode != 0 ||
      (normalizada.find("successfully paired") == std::string::npos &&
       normalizada.find("already paired") == std::string::npos))
    throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                         "Não foi possível parear com " + endereco + ":" +
                             std::to_string(porta) +
                             ". Abra 'Parear dispositivo com código' no "
                             "Android e informe a porta e "
                             "o código atuais; ambos expiram rapidamente.");

  auto objeto = std::make_shared<Object>();
  objeto->definir(ingles ? "paired" : "pareado", Value::fromBoolean(true));
  objeto->definir(ingles ? "address" : "endereco",
                  Value::fromString(endereco + ":" + std::to_string(porta)));
  objeto->definir(ingles ? "message" : "mensagem", Value::fromString(mensagem));
  return Value::fromOwnedObject(objeto);
}

struct BluetoothDevice {
  std::string id;
  std::string nome;
  std::string estado;
};

std::vector<BluetoothDevice> listarBluetooth() {
  std::vector<BluetoothDevice> dispositivos;
#ifdef _WIN32
  const std::string powershell =
      ExternalProcess::localizar({"powershell.exe", "powershell"});
  if (powershell.empty())
    throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                         "Bluetooth indisponível: PowerShell não "
                         "encontrado para consultar o Windows.");
  const std::string script =
      "[Console]::OutputEncoding=[Text.UTF8Encoding]::new(); "
      "Get-PnpDevice -Class Bluetooth -ErrorAction SilentlyContinue | "
      "Where-Object {$_.FriendlyName} | "
      "ForEach-Object { ($_.InstanceId -replace '[\\r\\n\\t]',' ') + \"`t\" + "
      "($_.FriendlyName -replace '[\\r\\n\\t]',' ') + \"`t\" + $_.Status }; "
      "exit 0";
  const auto resultado = ExternalProcess::executar(
      powershell, {"-NoProfile", "-NonInteractive", "-Command", script}, 8000);
  if (!resultado.iniciado || resultado.timedOut || resultado.exitCode != 0)
    throw JLRuntimeError(
        JLErrorCode::DEVICE_CONNECTION,
        "Bluetooth indisponível no Windows: " +
            aparar(resultado.stderrText + " " + resultado.erro));
  std::istringstream linhas(resultado.stdoutText);
  std::string linha;
  while (std::getline(linhas, linha)) {
    std::istringstream campos(aparar(linha));
    BluetoothDevice item;
    std::getline(campos, item.id, '\t');
    std::getline(campos, item.nome, '\t');
    std::getline(campos, item.estado);
    if (!item.id.empty() && !item.nome.empty())
      dispositivos.push_back(std::move(item));
  }
#else
  const std::string bluetoothctl = ExternalProcess::localizar({"bluetoothctl"});
  if (bluetoothctl.empty())
    throw JLRuntimeError(
        JLErrorCode::DEVICE_CONNECTION,
        "Bluetooth indisponível: bluetoothctl não encontrado.");
  const auto resultado =
      ExternalProcess::executar(bluetoothctl, {"devices"}, 8000);
  if (!resultado.iniciado || resultado.timedOut || resultado.exitCode != 0)
    throw JLRuntimeError(
        JLErrorCode::DEVICE_CONNECTION,
        "Bluetooth indisponível no Linux: " +
            aparar(resultado.stderrText + " " + resultado.erro));
  std::istringstream linhas(resultado.stdoutText);
  std::string prefixo, id, nome;
  while (linhas >> prefixo >> id) {
    std::getline(linhas, nome);
    nome = aparar(nome);
    if (prefixo == "Device" && !id.empty())
      dispositivos.push_back({id, nome, "conhecido"});
  }
#endif
  return dispositivos;
}

Value listaBluetoothValor() {
  auto lista = std::make_shared<List>();
  for (const auto &dispositivo : listarBluetooth()) {
    auto objeto = std::make_shared<Object>();
    objeto->definir("identificador", Value::fromString(dispositivo.id));
    objeto->definir("nome", Value::fromString(dispositivo.nome));
    objeto->definir("estado_sistema",
                    Value::fromString(aparar(dispositivo.estado)));
    objeto->definir("transporte", Value::fromString("bluetooth"));
    lista->adicionar(Value::fromOwnedObject(objeto));
  }
  return Value::fromOwnedLista(lista);
}

std::shared_ptr<Connection>
conexaoBluetooth(const std::vector<Value> &argumentos) {
  if (argumentos.size() != 1 || argumentos[0].tipo != ValueType::STRING ||
      argumentos[0].texto.empty())
    throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                         "conector.bluetooth() espera o nome ou "
                         "identificador de um dispositivo.");
  std::string busca = argumentos[0].texto;
  std::string buscaMin = busca;
  std::transform(
      buscaMin.begin(), buscaMin.end(), buscaMin.begin(),
      [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  const auto dispositivos = listarBluetooth();
  auto encontrado =
      std::find_if(dispositivos.begin(), dispositivos.end(),
                   [&](const BluetoothDevice &item) {
                     std::string nome = item.nome;
                     std::transform(nome.begin(), nome.end(), nome.begin(),
                                    [](unsigned char c) {
                                      return static_cast<char>(std::tolower(c));
                                    });
                     return item.id == busca || nome == buscaMin;
                   });
  if (encontrado == dispositivos.end())
    throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                         "Dispositivo Bluetooth inexistente: " + busca + ".");

  return std::make_shared<BluetoothConnection>(
      ConnectionState::UNSUPPORTED, encontrado->nome, encontrado->id,
      timeoutPadrao,
      std::unordered_map<std::string, std::string>{
          {"estado_sistema", encontrado->estado},
          {"motivo", "nenhum_protocolo_mobile_autorizado_disponivel"}});
}
} // namespace

Module *ConnectorModule::criar() {
  auto owner = std::make_unique<Module>("conector");
  auto *conector = owner.get();
  const auto adb = std::make_shared<AdbAdapter>();

  conector->definirNativo("usb", [adb](const std::vector<Value> &argumentos) {
    return Value::fromNative(conexaoUsb(adb, argumentos));
  });
  conector->definirNativoNomeado(
      "ip", {"address", "port", "timeout"},
      [](const CallArguments &argumentos) {
        return Value::fromNative(conexaoIp(argumentosConector(argumentos)));
      });
  conector->definirNativoNomeado("adb", {"address", "port", "timeout"},
                                 [adb](const CallArguments &argumentos) {
                                   return Value::fromNative(conexaoAdb(
                                       adb, argumentosConector(argumentos)));
                                 });
  conector->definirNativo("adbPair",
                          [adb](const std::vector<Value> &argumentos) {
                            return parearIpValor(adb, argumentos, true);
                          });
  conector->definirNativo(
      "adbDevices", [adb](const std::vector<Value> &argumentos) {
        if (argumentos.size() > 1)
          throw JLRuntimeError(
              JLErrorCode::DEVICE_CONNECTION,
              "connector.adbDevices() aceita somente opções de timeout.");
        const auto timeout = extrairTimeout(argumentos, 0);
        if (!adb->disponivel())
          throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                               "ADB não encontrado. Instale o Android "
                               "Platform Tools ou configure JLS_ADB_PATH.");
        auto lista = std::make_shared<List>();
        for (const auto &dispositivo : adb->listar(timeout))
          lista->adicionar(dispositivoAdbValor(dispositivo));
        return Value::fromOwnedLista(lista);
      });
  conector->definirAliasNativo("parearAdb", "adbPair");
  conector->definirAliasNativo("dispositivosAdb", "adbDevices");
  conector->definirNativo(
      "bluetooth", [](const std::vector<Value> &argumentos) {
        return Value::fromNative(conexaoBluetooth(argumentos));
      });

  auto usbOwner = std::make_unique<Module>("usb");
  auto *usb = usbOwner.get();
  const auto listarUsb = [adb](const std::vector<Value> &argumentos) {
    if (argumentos.size() > 1)
      throw JLRuntimeError(
          JLErrorCode::DEVICE_CONNECTION,
          "usb.listar()/list() aceita apenas opções de timeout.");
    const std::uint32_t timeout = extrairTimeout(argumentos, 0);
    if (!adb->disponivel())
      throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                           "ADB indisponível: instale o Android Platform "
                           "Tools ou configure JLS_ADB_PATH.");
    auto lista = std::make_shared<List>();
    for (const auto &dispositivo : apenasUsb(adb->listar(timeout)))
      lista->adicionar(dispositivoAdbValor(dispositivo));
    return Value::fromOwnedLista(lista);
  };
  usb->definirNativo("listar", listarUsb);
  usb->definirNativo("list", listarUsb);
  usb->definirNativo("__call", [adb](const std::vector<Value> &a) {
    return Value::fromNative(conexaoUsb(adb, a));
  });
  usb->definirAliasNativo("conectar", "__call");
  usb->definirAliasNativo("connect", "__call");
  conector->definirSubmodulo("usb", std::move(usbOwner));

  auto ipOwner = std::make_unique<Module>("ip");
  auto *ip = ipOwner.get();
  ip->definirNativo("parear", [adb](const std::vector<Value> &argumentos) {
    return parearIpValor(adb, argumentos, false);
  });
  ip->definirNativo("pair", [adb](const std::vector<Value> &argumentos) {
    return parearIpValor(adb, argumentos, true);
  });
  ip->definirNativoNomeado(
      "__call", {"address", "port", "timeout"}, [](const CallArguments &a) {
        return Value::fromNative(conexaoIp(argumentosConector(a)));
      });
  ip->definirAliasNativo("conectar", "__call");
  ip->definirAliasNativo("connect", "__call");
  ip->definirNativoNomeado(
      "adb", {"address", "port", "timeout"}, [adb](const CallArguments &a) {
        return Value::fromNative(conexaoAdb(adb, argumentosConector(a)));
      });
  ip->definirAliasNativo("conectarAdb", "adb");
  ip->definirAliasNativo("connectAdb", "adb");
  conector->definirSubmodulo("ip", std::move(ipOwner));

  auto bluetoothOwner = std::make_unique<Module>("bluetooth");
  auto *bluetooth = bluetoothOwner.get();
  const auto listarBt = [](const std::vector<Value> &argumentos) {
    if (!argumentos.empty())
      throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                           "bluetooth.listar()/list() não recebe argumentos.");
    return listaBluetoothValor();
  };
  bluetooth->definirNativo("listar", listarBt);
  bluetooth->definirNativo("list", listarBt);
  bluetooth->definirNativo("__call", [](const std::vector<Value> &a) {
    return Value::fromNative(conexaoBluetooth(a));
  });
  bluetooth->definirAliasNativo("conectar", "__call");
  bluetooth->definirAliasNativo("connect", "__call");
  conector->definirSubmodulo("bluetooth", std::move(bluetoothOwner));
  return owner.release();
}
