#include "std/mobile/mobile_module.hpp"

#include "diagnostics/runtime_error.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/value.hpp"
#include "std/connector/connection.hpp"
#include "std/mobile/android_device.hpp"

#include <memory>
#include <stdexcept>

Module *MobileModule::criar() {
  auto *mobile = new Module("mobile");
  const auto conectar = [](const std::vector<Value> &argumentos) {
    if (argumentos.size() != 1 ||
        argumentos[0].tipo != ValueType::NATIVE_OBJECT)
      throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                           "mobile.conectar()/connect() exige um objeto "
                           "Connection válido criado por #connector.");
    auto conexao = std::dynamic_pointer_cast<Connection>(argumentos[0].nativo);
    if (!conexao)
      throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                           "mobile.conectar()/connect() recebeu um objeto "
                           "incompatível; use uma Connection de #connector.");
    if (conexao->encerrada())
      throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                           "A conexão mobile foi encerrada.");
    const ConnectionState estado = conexao->estadoAtual();
    if (estado == ConnectionState::UNAUTHORIZED)
      throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                           "Dispositivo Android não autorizado. Confirme a "
                           "autorização ADB no celular.");
    if (estado == ConnectionState::OFFLINE)
      throw JLRuntimeError(
          JLErrorCode::DEVICE_CONNECTION,
          "MobileError: o Android está offline no ADB em " +
              conexao->enderecoAtual() + ":" +
              std::to_string(conexao->portaAtual()) +
              ". Essa porta de Depuração sem fio não está mais aceitando "
              "conexões. Desative e ative a Depuração sem fio, remova a "
              "entrada offline e use a nova porta exibida na tela principal do "
              "Android.");
    if (estado == ConnectionState::TIMEOUT)
      throw JLRuntimeError(
          JLErrorCode::DEVICE_CONNECTION,
          "ConnectorTimeoutError: o Android não respondeu no endereço " +
              conexao->enderecoAtual() + ":" +
              std::to_string(conexao->portaAtual()) + " após " +
              std::to_string(conexao->timeout()) +
              " ms. Use a porta de conexão exibida na tela principal da "
              "Depuração sem fio; ela normalmente é diferente da porta de "
              "pareamento.");
    if (estado == ConnectionState::UNAVAILABLE)
      throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                           "ADB indisponível. Instale Android Platform Tools "
                           "ou configure JLS_ADB_PATH.");
    if (estado == ConnectionState::DISCONNECTED &&
        conexao->identificadorAtual().empty())
      throw JLRuntimeError(
          JLErrorCode::DEVICE_CONNECTION,
          "Nenhum Android foi detectado pelo ADB. Use um cabo de dados, "
          "selecione Transferência de arquivos, ative a Depuração USB e aceite "
          "a chave RSA no celular.");
    const auto erroBackend = conexao->metadata().find("erro");
    if (estado == ConnectionState::ERROR &&
        erroBackend != conexao->metadata().end() &&
        !erroBackend->second.empty())
      throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                           "Falha na conexão Android/ADB: " +
                               erroBackend->second);
    if (estado != ConnectionState::CONNECTED)
      throw JLRuntimeError(
          JLErrorCode::DEVICE_CONNECTION,
          "Não foi possível conectar ao Android. Estado da conexão: " +
              nomeEstado(estado) + ".");
    if ((conexao->transporte() != ConnectionTransport::USB &&
         conexao->transporte() != ConnectionTransport::ADB) ||
        !conexao->adb())
      throw JLRuntimeError(JLErrorCode::DEVICE_CONNECTION,
                           "#mobile exige uma conexão Android criada por "
                           "connector.adb() ou connector.usb(); uma conexão "
                           "TCP genérica não identifica um celular.");
    return Value::fromNative(std::make_shared<AndroidDevice>(conexao));
  };
  mobile->definirNativo("conectar", conectar);
  mobile->definirAliasNativo("connect", "conectar");
  return mobile;
}
