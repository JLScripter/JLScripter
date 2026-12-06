#include "std/connector/adb_adapter.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <sstream>
#include <stdexcept>

namespace fs = std::filesystem;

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

ConnectionState estadoAdb(const std::string &estado) {
  if (estado == "device")
    return ConnectionState::CONNECTED;
  if (estado == "unauthorized")
    return ConnectionState::UNAUTHORIZED;
  if (estado == "offline")
    return ConnectionState::OFFLINE;
  if (estado == "no" || estado == "no permissions")
    return ConnectionState::UNAUTHORIZED;
  return ConnectionState::ERROR;
}
} // namespace

AdbAdapter::AdbAdapter() {
  std::vector<std::string> extras;
  if (const char *configurado = std::getenv("JLS_ADB_PATH")) {
    caminhoAdb = ExternalProcess::localizar({}, {configurado});
    return;
  }
  for (const char *variavel : {"ANDROID_SDK_ROOT", "ANDROID_HOME"}) {
    if (const char *raiz = std::getenv(variavel)) {
#ifdef _WIN32
      extras.push_back(
          (fs::u8path(raiz) / "platform-tools" / "adb.exe").u8string());
#else
      extras.push_back(
          (fs::u8path(raiz) / "platform-tools" / "adb").u8string());
#endif
    }
  }
#ifdef _WIN32
  if (const char *localAppData = std::getenv("LOCALAPPDATA")) {
    const fs::path local = fs::u8path(localAppData);
    extras.push_back(
        (local / "Android" / "Sdk" / "platform-tools" / "adb.exe").u8string());

    const fs::path pacotesWinget = local / "Microsoft" / "WinGet" / "Packages";
    std::error_code erroSistema;
    if (fs::is_directory(pacotesWinget, erroSistema)) {
      for (const auto &entrada :
           fs::directory_iterator(pacotesWinget, erroSistema)) {
        if (erroSistema)
          break;
        const std::string nome = entrada.path().filename().string();
        if (nome.rfind("Google.PlatformTools_", 0) == 0)
          extras.push_back(
              (entrada.path() / "platform-tools" / "adb.exe").u8string());
      }
    }
  }
  caminhoAdb = ExternalProcess::localizar({"adb.exe", "adb"}, extras);
#else
  if (const char *home = std::getenv("HOME"))
    extras.push_back(
        (fs::u8path(home) / "Android" / "Sdk" / "platform-tools" / "adb")
            .u8string());
  caminhoAdb = ExternalProcess::localizar({"adb"}, extras);
#endif
}

bool AdbAdapter::disponivel() const { return !caminhoAdb.empty(); }
const std::string &AdbAdapter::executavel() const { return caminhoAdb; }

ExternalProcessResult AdbAdapter::versao(std::uint32_t timeoutMs) const {
  return executar({"version"}, timeoutMs);
}

bool AdbAdapter::identificadorValido(const std::string &identificador) {
  return !identificador.empty() && identificador.size() <= 512 &&
         identificador.front() != '-' &&
         std::all_of(identificador.begin(), identificador.end(),
                     [](unsigned char c) {
                       return std::isalnum(c) || c == '.' || c == ':' ||
                              c == '-' || c == '_';
                     });
}

ExternalProcessResult
AdbAdapter::executar(const std::vector<std::string> &argumentos,
                     std::uint32_t timeoutMs) const {
  if (!disponivel()) {
    ExternalProcessResult resultado;
    resultado.erro =
        "ADB não está instalado ou não foi encontrado no PATH/Android SDK.";
    return resultado;
  }
  return ExternalProcess::executar(caminhoAdb, argumentos, timeoutMs);
}

std::vector<AdbDevice> AdbAdapter::listar(std::uint32_t timeoutMs) const {
  if (!disponivel())
    return {};
  const auto resultado = executar({"devices", "-l"}, timeoutMs);
  if (!resultado.iniciado || resultado.timedOut || resultado.exitCode != 0)
    throw std::runtime_error(
        resultado.timedOut
            ? "Timeout ao consultar dispositivos ADB."
            : "Falha ao consultar dispositivos ADB: " +
                  aparar(resultado.stderrText + " " + resultado.erro));

  std::vector<AdbDevice> dispositivos;
  std::istringstream linhas(resultado.stdoutText);
  std::string linha;
  while (std::getline(linhas, linha)) {
    linha = aparar(linha);
    if (linha.empty() || linha.rfind("List of devices", 0) == 0 ||
        linha.front() == '*')
      continue;
    std::istringstream campos(linha);
    AdbDevice dispositivo;
    std::string estado;
    campos >> dispositivo.serial >> estado;
    if (dispositivo.serial.empty() || estado.empty())
      continue;
    dispositivo.estado = estadoAdb(estado);
    std::string campo;
    while (campos >> campo) {
      const size_t separador = campo.find(':');
      if (separador != std::string::npos && separador > 0)
        dispositivo.metadata[campo.substr(0, separador)] =
            campo.substr(separador + 1);
    }
    dispositivos.push_back(std::move(dispositivo));
  }
  return dispositivos;
}

ConnectionState AdbAdapter::verificar(const std::string &serial,
                                      std::uint32_t timeoutMs) const {
  if (!disponivel())
    return ConnectionState::UNAVAILABLE;
  if (!identificadorValido(serial))
    return ConnectionState::ERROR;

  // Consultar o transporte específico evita depender de uma listagem global
  // que pode ficar lenta quando existe outro dispositivo ADB travado.
  const auto resultado = executar({"-s", serial, "get-state"}, timeoutMs);
  if (resultado.timedOut)
    return ConnectionState::TIMEOUT;
  std::string resposta = aparar(resultado.stdoutText);
  std::transform(
      resposta.begin(), resposta.end(), resposta.begin(),
      [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  std::string detail = resposta + " " + resultado.stderrText;
  std::transform(
      detail.begin(), detail.end(), detail.begin(),
      [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  if (detail.find("unauthorized") != std::string::npos ||
      detail.find("no permissions") != std::string::npos)
    return ConnectionState::UNAUTHORIZED;
  if (detail.find("offline") != std::string::npos)
    return ConnectionState::OFFLINE;
  if (!resultado.iniciado || resultado.exitCode != 0)
    return ConnectionState::DISCONNECTED;
  if (resposta == "device")
    return ConnectionState::CONNECTED;
  return ConnectionState::ERROR;
}

ExternalProcessResult AdbAdapter::conectarIp(const std::string &endereco,
                                             std::uint16_t porta,
                                             std::uint32_t timeoutMs) const {
  return executar({"connect", endereco + ":" + std::to_string(porta)},
                  timeoutMs);
}

ExternalProcessResult AdbAdapter::parearIp(const std::string &endereco,
                                           std::uint16_t porta,
                                           const std::string &codigo,
                                           std::uint32_t timeoutMs) const {
  return executar({"pair", endereco + ":" + std::to_string(porta), codigo},
                  timeoutMs);
}

ExternalProcessResult AdbAdapter::desconectar(const std::string &alvo,
                                              std::uint32_t timeoutMs) const {
  if (!identificadorValido(alvo)) {
    ExternalProcessResult resultado;
    resultado.erro = "Endereço ADB inválido para desconexão.";
    return resultado;
  }
  return executar({"disconnect", alvo}, timeoutMs);
}

ExternalProcessResult
AdbAdapter::executarNoDispositivo(const std::string &serial,
                                  const std::vector<std::string> &argumentos,
                                  std::uint32_t timeoutMs) const {
  if (!identificadorValido(serial)) {
    ExternalProcessResult resultado;
    resultado.erro = "Identificador ADB inválido.";
    return resultado;
  }
  std::vector<std::string> completos = {"-s", serial};
  completos.insert(completos.end(), argumentos.begin(), argumentos.end());
  return executar(completos, timeoutMs);
}
