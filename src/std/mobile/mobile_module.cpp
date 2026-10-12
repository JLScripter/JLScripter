#include "std/mobile/mobile_module.hpp"

#include "std/mobile/android_device.hpp"
#include "std/connector/connection.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/value.hpp"

#include <memory>
#include <stdexcept>

Module *MobileModule::criar()
{
    auto *mobile = new Module("mobile");
    const auto conectar = [](const std::vector<Value> &argumentos)
    {
        if (argumentos.size() != 1 || argumentos[0].tipo != ValueType::NATIVE_OBJECT)
            throw std::runtime_error("mobile.conectar()/connect() exige um objeto Connection válido criado por #connector.");
        auto conexao = std::dynamic_pointer_cast<Connection>(argumentos[0].nativo);
        if (!conexao)
            throw std::runtime_error("mobile.conectar()/connect() recebeu um objeto incompatível; use uma Connection de #connector.");
        if (conexao->encerrada())
            throw std::runtime_error("A conexão mobile foi encerrada.");
        const ConnectionState estado = conexao->estadoAtual();
        if (estado == ConnectionState::UNAUTHORIZED)
            throw std::runtime_error("Dispositivo Android não autorizado. Confirme a autorização ADB no celular.");
        if (estado == ConnectionState::OFFLINE)
            throw std::runtime_error(
                "MobileError: o Android está offline no ADB em " + conexao->enderecoAtual() +
                ":" + std::to_string(conexao->portaAtual()) +
                ". Essa porta de Depuração sem fio não está mais aceitando conexões. Desative e ative a Depuração sem fio, remova a entrada offline e use a nova porta exibida na tela principal do Android.");
        if (estado == ConnectionState::TIMEOUT)
            throw std::runtime_error(
                "ConnectorTimeoutError: o Android não respondeu no endereço " +
                conexao->enderecoAtual() + ":" + std::to_string(conexao->portaAtual()) +
                " após " + std::to_string(conexao->timeout()) +
                " ms. Use a porta de conexão exibida na tela principal da Depuração sem fio; ela normalmente é diferente da porta de pareamento.");
        if (estado == ConnectionState::UNAVAILABLE)
            throw std::runtime_error("ADB indisponível. Instale Android Platform Tools ou configure JLS_ADB_PATH.");
        if (estado == ConnectionState::DISCONNECTED && conexao->identificadorAtual().empty())
            throw std::runtime_error("Nenhum Android foi detectado pelo ADB. Use um cabo de dados, selecione Transferência de arquivos, ative a Depuração USB e aceite a chave RSA no celular.");
        const auto erroBackend = conexao->metadata().find("erro");
        if (estado == ConnectionState::ERROR && erroBackend != conexao->metadata().end() && !erroBackend->second.empty())
            throw std::runtime_error("Falha na conexão Android/ADB: " + erroBackend->second);
        if (estado != ConnectionState::CONNECTED)
            throw std::runtime_error("Não foi possível conectar ao Android. Estado da conexão: " + nomeEstado(estado) + ".");
        if ((conexao->transporte() != ConnectionTransport::USB && conexao->transporte() != ConnectionTransport::ADB) || !conexao->adb())
            throw std::runtime_error("#mobile exige uma conexão Android criada por connector.adb() ou connector.usb(); uma conexão TCP genérica não identifica um celular.");
        return Value::fromNative(std::make_shared<AndroidDevice>(conexao));
    };
    mobile->definirNativo("conectar", conectar);
    mobile->definirNativo("connect", conectar);
    return mobile;
}
