#include "std/mobile/android_device.hpp"
#include "diagnostics/runtime_error.hpp"
#include <charconv>
#include <cmath>

#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include "runtime/core/value.hpp"
#include "std/connector/adb_adapter.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

namespace {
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

std::vector<std::string> separar(const std::string &linha) {
  std::istringstream entrada(linha);
  std::vector<std::string> campos;
  std::string campo;
  while (entrada >> campo)
    campos.push_back(campo);
  return campos;
}

double numeric(const std::string &text) {
  long long result = 0;
  const auto parsed =
      std::from_chars(text.data(), text.data() + text.size(), result);
  if (text.empty() || text.size() > 20 || parsed.ec != std::errc{} ||
      parsed.ptr != text.data() + text.size() ||
      std::abs(static_cast<long double>(result)) > 8796093022207.0L)
    throw JLRuntimeError(
        JLErrorCode::DEVICE_CONNECTION,
        "MobileDataError: numero recebido do Android e invalido ou excessivo.",
        "mobile");
  return static_cast<double>(result);
}
bool numeroInteiro(const std::string &text) {
  if (text.empty())
    return false;
  const auto start = text[0] == '-' ? 1U : 0U;
  return start < text.size() &&
         std::all_of(
             text.begin() + start, text.end(),
             [](unsigned char c) { return c >= '0' && c <= '9'; });
}
std::unordered_map<std::string, std::string>
paresDoAndroid(const std::string &texto) {
  std::unordered_map<std::string, std::string> resultado;
  std::istringstream linhas(texto);
  std::string linha;
  while (std::getline(linhas, linha)) {
    const size_t separador = linha.find(':');
    if (separador == std::string::npos)
      continue;
    resultado[aparar(linha.substr(0, separador))] =
        aparar(linha.substr(separador + 1));
  }
  return resultado;
}

std::string extrairIp(const std::string &texto) {
  const std::string prefixo = "src ";
  const size_t inicio = texto.find(prefixo);
  if (inicio == std::string::npos)
    return {};
  const size_t valorInicio = inicio + prefixo.size();
  const size_t fim = texto.find_first_of(" \r\n\t", valorInicio);
  return texto.substr(valorInicio, fim == std::string::npos
                                       ? std::string::npos
                                       : fim - valorInicio);
}
} // namespace

AndroidDevice::AndroidDevice(std::shared_ptr<Connection> conexaoRecebida)
    : MobileDevice("mobile_android", std::move(conexaoRecebida)) {}

std::string
AndroidDevice::consultarTexto(const std::vector<std::string> &argumentos,
                              const std::string &recurso) const {
  std::lock_guard<std::recursive_mutex> lock(cacheMutex);
  if (!conexao || conexao->encerrada())
    throw std::runtime_error("Conexão encerrada ao consultar " + recurso + ".");
  const ConnectionState estado = conexao->estadoAtual(false);
  if (estado == ConnectionState::UNAUTHORIZED)
    throw std::runtime_error("Dispositivo Android não autorizado. Confirme a "
                             "chave de depuração USB no aparelho.");
  if (estado != ConnectionState::CONNECTED)
    throw std::runtime_error(
        "Dispositivo Android desconectado ou indisponível ao consultar " +
        recurso + ". Estado: " + nomeEstado(estado) + ".");
  const auto adb = conexao->adb();
  if (!adb || !adb->disponivel())
    throw std::runtime_error("ADB indisponível para consultar " + recurso +
                             ".");

  std::string key;
  for (const auto &part : argumentos) {
    key += part;
    key += '\0';
  }
  const auto found = cache.find(key);
  if (found != cache.end() &&
      found->second.expiry > std::chrono::steady_clock::now())
    return found->second.text;
  const auto resultado = adb->executarNoDispositivo(
      conexao->identificadorAtual(), argumentos, conexao->timeout());
  if (resultado.timedOut)
    throw std::runtime_error("Timeout ao consultar " + recurso +
                             " no Android.");
  if (!resultado.iniciado || resultado.exitCode != 0)
    throw std::runtime_error(
        "Falha do ADB ao consultar " + recurso + ": " +
        aparar(resultado.stderrText + " " + resultado.erro));
  const std::string texto = aparar(resultado.stdoutText);
  if (texto.empty())
    throw std::runtime_error(
        "Informação não suportada pelo dispositivo/transporte: " + recurso +
        ".");
  cache[key] = {texto,
                std::chrono::steady_clock::now() +
                    std::chrono::milliseconds(argumentos.size() > 1 &&
                                                      argumentos[1] == "getprop"
                                                  ? 30000
                                                  : 250)};
  return texto;
}

Value AndroidDevice::bateria(bool ingles) const {
  const auto campos = paresDoAndroid(
      consultarTexto({"shell", "dumpsys", "battery"}, "bateria"));
  auto objeto = std::make_shared<Object>();
  const auto nivel = campos.find("level");
  if (nivel != campos.end() && numeroInteiro(nivel->second))
    objeto->definir(ingles ? "level" : "nivel",
                    Value::fromNumber(numeric(nivel->second)));
  if (nivel != campos.end()) {
    const auto scale = campos.find("scale");
    const double maximum = scale == campos.end() ? 100 : numeric(scale->second),
                 level = numeric(nivel->second);
    if (maximum <= 0 || level < 0 || level > maximum)
      throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                           "MobileDataError: nivel de bateria inconsistente.",
                           "mobile.battery");
    objeto->definir("percentual", Value::fromNumber(level * 100 / maximum));
    objeto->definir("percent", Value::fromNumber(level * 100 / maximum));
  }
  const auto status = campos.find("status");
  if (status != campos.end() && numeroInteiro(status->second)) {
    const auto codeValue = numeric(status->second);
    if (codeValue < 0 || codeValue > 100)
      throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                           "MobileDataError: status de bateria invalido.",
                           "mobile.battery");
    const int codigo = static_cast<int>(codeValue);
    objeto->definir(ingles ? "charging" : "carregando",
                    Value::fromBoolean(codigo == 2 || codigo == 5));
    static const std::unordered_map<int, std::pair<std::string, std::string>>
        estados = {{1, {"desconhecido", "unknown"}},
                   {2, {"carregando", "charging"}},
                   {3, {"descarregando", "discharging"}},
                   {4, {"sem_carregar", "not_charging"}},
                   {5, {"cheia", "full"}}};
    const auto encontrado = estados.find(codigo);
    objeto->definir(
        "status", Value::fromString(encontrado == estados.end()
                                        ? (ingles ? "unknown" : "desconhecido")
                                        : (ingles ? encontrado->second.second
                                                  : encontrado->second.first)));
  }
  const auto temperatura = campos.find("temperature");
  if (temperatura != campos.end() && numeroInteiro(temperatura->second))
    objeto->definir(ingles ? "temperature" : "temperatura",
                    Value::fromNumber(numeric(temperatura->second) / 10.0));
  if (objeto->tamanho() == 0)
    throw std::runtime_error(
        "Informação não suportada pelo dispositivo/transporte: bateria.");
  return Value::fromOwnedObject(objeto);
}

Value AndroidDevice::armazenamento(bool ingles) const {
  const std::string texto =
      consultarTexto({"shell", "df", "-k", "/data"}, "armazenamento");
  std::istringstream linhas(texto);
  std::string linha, ultima;
  while (std::getline(linhas, linha))
    if (!aparar(linha).empty())
      ultima = linha;
  auto campos = separar(ultima);
  // Older toolbox df wraps the filesystem name onto the preceding line.
  if (!campos.empty() && numeroInteiro(campos[0]))
    campos.insert(campos.begin(), "filesystem");
  if (campos.size() < 4 || !numeroInteiro(campos[1]) ||
      !numeroInteiro(campos[2]) || !numeroInteiro(campos[3]))
    throw std::runtime_error(
        "Formato de armazenamento não reconhecido no dispositivo Android.");
  auto objeto = std::make_shared<Object>();
  const auto total = numeric(campos[1]), used = numeric(campos[2]),
             free = numeric(campos[3]);
  if (total <= 0 || used < 0 || free < 0 || used > total || free > total)
    throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                         "MobileDataError: armazenamento inconsistente.",
                         "mobile.storage");
  objeto->definir("usado", Value::fromNumber(used * 1024));
  objeto->definir("usada", Value::fromNumber(used * 1024));
  objeto->definir("used", Value::fromNumber(used * 1024));
  objeto->definir("total", Value::fromNumber(total * 1024.0));
  objeto->definir(ingles ? "used" : "usado",
                  Value::fromNumber(numeric(campos[2]) * 1024.0));
  objeto->definir(ingles ? "free" : "livre",
                  Value::fromNumber(numeric(campos[3]) * 1024.0));
  objeto->definir(ingles ? "unit" : "unidade", Value::fromString("bytes"));
  return Value::fromOwnedObject(objeto);
}

Value AndroidDevice::memoria(bool ingles) const {
  const auto campos = paresDoAndroid(
      consultarTexto({"shell", "cat", "/proc/meminfo"}, "memória RAM"));
  auto lerKb = [&](const std::string &nome) -> double {
    const auto item = campos.find(nome);
    if (item == campos.end())
      return -1;
    const auto partes = separar(item->second);
    return partes.empty() || !numeroInteiro(partes[0]) ? -1
                                                       : numeric(partes[0]);
  };
  const double totalKb = lerKb("MemTotal");
  double livreKb = lerKb("MemAvailable");
  if (livreKb < 0)
    livreKb = lerKb("MemFree");
  if (totalKb < 0 || livreKb < 0)
    throw std::runtime_error(
        "Formato de memória RAM não reconhecido no dispositivo Android.");
  if (totalKb <= 0 || livreKb < 0 || livreKb > totalKb)
    throw JLRuntimeError(
        JLErrorCode::DEVICE_CONNECTION,
        "MobileDataError: memoria livre excede a memoria total.",
        "mobile.memory");
  auto objeto = std::make_shared<Object>();
  objeto->definir("usado", Value::fromNumber((totalKb - livreKb) * 1024));
  objeto->definir("usada", Value::fromNumber((totalKb - livreKb) * 1024));
  objeto->definir("used", Value::fromNumber((totalKb - livreKb) * 1024));
  objeto->definir("total", Value::fromNumber(totalKb * 1024.0));
  objeto->definir(ingles ? "used" : "usada",
                  Value::fromNumber((totalKb - livreKb) * 1024.0));
  objeto->definir(ingles ? "free" : "livre",
                  Value::fromNumber(livreKb * 1024.0));
  objeto->definir(ingles ? "unit" : "unidade", Value::fromString("bytes"));
  return Value::fromOwnedObject(objeto);
}

bool AndroidDevice::possuiMetodo(const std::string &nome) const {
  static const std::unordered_set<std::string> metodos = {
      "marca",        "brand",   "modelo",        "model",
      "sistema",      "system",  "versao",        "version",
      "bateria",      "battery", "armazenamento", "storage",
      "memoria",      "memory",  "cpu",           "ip",
      "estado",       "state",   "capacidades",   "capabilities",
      "estatisticas", "stats",   "atualizar",     "refresh"};
  return metodos.count(nome) != 0;
}

Value AndroidDevice::capacidades(bool ingles) const {
  auto lista = std::make_shared<List>();
  const std::vector<std::pair<std::string, std::function<void()>>> sondas = {
      {ingles ? "brand" : "marca",
       [&] {
         consultarTexto({"shell", "getprop", "ro.product.manufacturer"},
                        "marca");
       }},
      {ingles ? "model" : "modelo",
       [&] {
         consultarTexto({"shell", "getprop", "ro.product.model"}, "modelo");
       }},
      {ingles ? "system" : "sistema",
       [&] {
         consultarTexto({"shell", "getprop", "ro.build.version.release"},
                        "sistema");
       }},
      {ingles ? "version" : "versao",
       [&] {
         consultarTexto({"shell", "getprop", "ro.build.version.release"},
                        "versão");
       }},
      {ingles ? "battery" : "bateria", [&] { bateria(ingles); }},
      {ingles ? "storage" : "armazenamento", [&] { armazenamento(ingles); }},
      {ingles ? "memory" : "memoria", [&] { memoria(ingles); }},
      {"cpu", [&] {
         consultarTexto({"shell", "getprop", "ro.product.cpu.abi"}, "CPU");
       }}};
  for (const auto &sonda : sondas) {
    try {
      sonda.second();
      lista->adicionar(Value::fromString(sonda.first));
    } catch (const std::exception &) {
    }
  }
  try {
    std::string endereco;
    try {
      endereco =
          consultarTexto({"shell", "getprop", "dhcp.wlan0.ipaddress"}, "IP");
    } catch (const std::exception &) {
      endereco = extrairIp(consultarTexto({"shell", "ip", "route"}, "IP"));
    }
    if (!endereco.empty())
      lista->adicionar(Value::fromString("ip"));
  } catch (const std::exception &) {
  }
  return Value::fromOwnedLista(lista);
}

Value AndroidDevice::estatisticas(bool ingles) const {
  auto objeto = std::make_shared<Object>();
  auto erros = std::make_shared<Object>();
  const auto tentar = [&](const std::string &nome,
                          const std::function<Value()> &obter) {
    try {
      objeto->definir(nome, obter());
    } catch (const std::exception &erro) {
      erros->definir(nome, Value::fromString(erro.what()));
    }
  };
  tentar(ingles ? "brand" : "marca", [&] {
    return Value::fromString(consultarTexto(
        {"shell", "getprop", "ro.product.manufacturer"}, "marca"));
  });
  tentar(ingles ? "model" : "modelo", [&] {
    return Value::fromString(
        consultarTexto({"shell", "getprop", "ro.product.model"}, "modelo"));
  });
  tentar(ingles ? "system" : "sistema", [&] {
    consultarTexto({"shell", "getprop", "ro.build.version.release"}, "sistema");
    return Value::fromString("Android");
  });
  tentar(ingles ? "version" : "versao", [&] {
    return Value::fromString(consultarTexto(
        {"shell", "getprop", "ro.build.version.release"}, "versão"));
  });
  tentar(ingles ? "battery" : "bateria", [&] { return bateria(ingles); });
  tentar(ingles ? "storage" : "armazenamento",
         [&] { return armazenamento(ingles); });
  tentar(ingles ? "memory" : "memoria", [&] { return memoria(ingles); });
  tentar("cpu", [&] {
    return Value::fromString(
        consultarTexto({"shell", "getprop", "ro.product.cpu.abi"}, "CPU"));
  });
  tentar("ip", [&] {
    try {
      return Value::fromString(
          consultarTexto({"shell", "getprop", "dhcp.wlan0.ipaddress"}, "IP"));
    } catch (const std::exception &) {
      const std::string endereco =
          extrairIp(consultarTexto({"shell", "ip", "route"}, "IP"));
      if (endereco.empty())
        throw std::runtime_error(
            "Informação não suportada pelo dispositivo/transporte: IP.");
      return Value::fromString(endereco);
    }
  });
  auto dadosConexao = std::make_shared<Object>();
  dadosConexao->definir(
      ingles ? "type" : "tipo",
      Value::fromString(nomeTransporte(conexao->transporte())));
  dadosConexao->definir(
      ingles ? "state" : "estado",
      Value::fromString(ingles ? nomeEstadoIngles(conexao->estadoAtual())
                               : nomeEstado(conexao->estadoAtual())));
  dadosConexao->definir(ingles ? "address" : "endereco",
                        Value::fromString(conexao->enderecoAtual()));
  dadosConexao->definir(ingles ? "port" : "porta",
                        Value::fromNumber(conexao->portaAtual()));
  objeto->definir(ingles ? "connection" : "conexao",
                  Value::fromOwnedObject(dadosConexao));
  if (erros->tamanho() > 0)
    objeto->definir(ingles ? "errors" : "erros", Value::fromOwnedObject(erros));

  return Value::fromOwnedObject(objeto);
}

Value AndroidDevice::executarMetodo(const std::string &nome,
                                    const std::vector<Value> &argumentos) {
  if (!argumentos.empty())
    throw std::runtime_error("O método mobile '" + nome +
                             "' não recebe argumentos.");
  if (nome == "refresh" || nome == "atualizar") {
    std::lock_guard<std::recursive_mutex> lock(cacheMutex);
    cache.clear();
    conexao->estadoAtual();
    return Value::fromBoolean(true);
  }
  const bool ingles = nome == "brand" || nome == "model" || nome == "system" ||
                      nome == "version" || nome == "battery" ||
                      nome == "storage" || nome == "memory" ||
                      nome == "state" || nome == "capabilities" ||
                      nome == "stats";
  if (nome == "estado" || nome == "state")
    return Value::fromString(ingles ? nomeEstadoIngles(conexao->estadoAtual())
                                    : nomeEstado(conexao->estadoAtual()));
  if (nome == "marca" || nome == "brand")
    return Value::fromString(consultarTexto(
        {"shell", "getprop", "ro.product.manufacturer"}, "marca"));
  if (nome == "modelo" || nome == "model")
    return Value::fromString(
        consultarTexto({"shell", "getprop", "ro.product.model"}, "modelo"));
  if (nome == "sistema" || nome == "system") {
    consultarTexto({"shell", "getprop", "ro.build.version.release"}, "sistema");
    return Value::fromString("Android");
  }
  if (nome == "versao" || nome == "version")
    return Value::fromString(consultarTexto(
        {"shell", "getprop", "ro.build.version.release"}, "versão"));
  if (nome == "bateria" || nome == "battery")
    return bateria(ingles);
  if (nome == "armazenamento" || nome == "storage")
    return armazenamento(ingles);
  if (nome == "memoria" || nome == "memory")
    return memoria(ingles);
  if (nome == "cpu")
    return Value::fromString(
        consultarTexto({"shell", "getprop", "ro.product.cpu.abi"}, "CPU"));
  if (nome == "ip") {
    try {
      return Value::fromString(
          consultarTexto({"shell", "getprop", "dhcp.wlan0.ipaddress"}, "IP"));
    } catch (const std::exception &) {
      const std::string endereco =
          extrairIp(consultarTexto({"shell", "ip", "route"}, "IP"));
      if (endereco.empty())
        throw std::runtime_error(
            "Informação não suportada pelo dispositivo/transporte: IP.");
      return Value::fromString(endereco);
    }
  }
  if (nome == "capacidades" || nome == "capabilities")
    return capacidades(ingles);
  if (nome == "estatisticas" || nome == "stats")
    return estatisticas(ingles);
  throw std::runtime_error("Recurso mobile não suportado: " + nome + ".");
}
