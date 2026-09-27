#include "whatsapp_module.hpp"

#include "../../api/api_functions.hpp"
#include "../../runtime/list.hpp"
#include "../../runtime/object.hpp"

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
    struct ClienteWhatsApp
    {
        int id = 0;
        std::string nome;
        std::string token;
        std::string phoneNumberId;
        std::string versao;
        std::string baseUrl;
        Module *modulo = nullptr;
    };

    struct EstadoWhatsApp
    {
        std::vector<std::shared_ptr<ClienteWhatsApp>> clientes;
        std::shared_ptr<ClienteWhatsApp> atual;
    };

    std::string escaparJson(const std::string &texto)
    {
        std::string resultado;
        resultado.reserve(texto.size() + 8);
        for (const unsigned char c : texto)
        {
            switch (c)
            {
            case '\\': resultado += "\\\\"; break;
            case '"': resultado += "\\\""; break;
            case '\n': resultado += "\\n"; break;
            case '\r': resultado += "\\r"; break;
            case '\t': resultado += "\\t"; break;
            default:
                if (c < 0x20)
                {
                    static constexpr char hex[] = "0123456789abcdef";
                    resultado += "\\u00";
                    resultado.push_back(hex[(c >> 4) & 0x0F]);
                    resultado.push_back(hex[c & 0x0F]);
                }
                else resultado.push_back(static_cast<char>(c));
            }
        }
        return resultado;
    }

    std::string campo(const Value &configuracao,
                      const std::vector<std::string> &nomes,
                      bool obrigatorio = false)
    {
        if (configuracao.tipo != ValueType::OBJECT || !configuracao.objeto)
            throw std::runtime_error("whatsapp.criar espera um objeto de configuracao.");
        for (const auto &nome : nomes)
            if (configuracao.objeto->existe(nome))
                return configuracao.objeto->obter(nome).toString();
        if (obrigatorio)
            throw std::runtime_error("Configuracao do WhatsApp incompleta: informe '" + nomes.front() + "'.");
        return "";
    }

    std::string limparBarraFinal(std::string valor)
    {
        while (!valor.empty() && valor.back() == '/') valor.pop_back();
        return valor;
    }

    Value enviarCloudApi(const std::shared_ptr<ClienteWhatsApp> &cliente,
                         const std::string &json)
    {
        if (!cliente || cliente->token.empty() || cliente->phoneNumberId.empty())
            throw std::runtime_error("Cliente WhatsApp nao esta configurado.");
        auto *cabecalhos = new Object();
        cabecalhos->definir("Authorization", Value::fromString("Bearer " + cliente->token));
        cabecalhos->definir("Content-Type", Value::fromString("application/json; charset=utf-8"));
        const std::string endpoint = cliente->baseUrl + "/" + cliente->versao + "/" +
                                     cliente->phoneNumberId + "/messages";
        return requisicaoValor("POST", endpoint, Value::fromString(json), Value::fromObject(cabecalhos));
    }

    std::string envelopeTexto(const std::string &para, const std::string &texto)
    {
        return "{\"messaging_product\":\"whatsapp\",\"recipient_type\":\"individual\",\"to\":\"" +
               escaparJson(para) + "\",\"type\":\"text\",\"text\":{\"preview_url\":false,\"body\":\"" +
               escaparJson(texto) + "\"}}";
    }

    std::shared_ptr<ClienteWhatsApp> localizar(const std::shared_ptr<EstadoWhatsApp> &estado,
                                               const Value &chave)
    {
        for (const auto &cliente : estado->clientes)
        {
            if ((chave.tipo == ValueType::NUMBER && cliente->id == static_cast<int>(chave.numero)) ||
                (chave.tipo == ValueType::STRING && cliente->nome == chave.texto))
                return cliente;
        }
        throw std::runtime_error("Cliente WhatsApp nao encontrado.");
    }

    Module *criarModuloCliente(const std::shared_ptr<ClienteWhatsApp> &cliente)
    {
        auto *modulo = new Module("whatsapp.client");
        modulo->definirNativo("info", [cliente](const std::vector<Value> &argumentos) -> Value {
            if (!argumentos.empty()) throw std::runtime_error("whatsapp.info nao recebe argumentos.");
            auto *info = new Object();
            info->definir("id", Value::fromNumber(cliente->id));
            info->definir("nome", Value::fromString(cliente->nome));
            info->definir("phoneNumberId", Value::fromString(cliente->phoneNumberId));
            info->definir("versao", Value::fromString(cliente->versao));
            info->definir("baseUrl", Value::fromString(cliente->baseUrl));
            info->definir("configurado", Value::fromBoolean(true));
            return Value::fromObject(info);
        });

        auto *mensagem = new Module("whatsapp.client.mensagem");
        auto enviarTexto = [cliente](const std::vector<Value> &argumentos) -> Value {
            if (argumentos.size() != 2)
                throw std::runtime_error("mensagem.enviar espera destinatario e texto.");
            return enviarCloudApi(cliente, envelopeTexto(argumentos[0].toString(), argumentos[1].toString()));
        };
        mensagem->definirNativo("enviar", enviarTexto);
        mensagem->definirNativo("send", enviarTexto);

        auto enviarImagem = [cliente](const std::vector<Value> &argumentos) -> Value {
            if (argumentos.size() < 2 || argumentos.size() > 3)
                throw std::runtime_error("mensagem.enviarImagem espera destinatario, URL e legenda opcional.");
            std::string media = "{\"link\":\"" + escaparJson(argumentos[1].toString()) + "\"";
            if (argumentos.size() == 3) media += ",\"caption\":\"" + escaparJson(argumentos[2].toString()) + "\"";
            media += "}";
            const std::string json = "{\"messaging_product\":\"whatsapp\",\"to\":\"" +
                escaparJson(argumentos[0].toString()) + "\",\"type\":\"image\",\"image\":" + media + "}";
            return enviarCloudApi(cliente, json);
        };
        mensagem->definirNativo("enviarImagem", enviarImagem);
        mensagem->definirNativo("sendImage", enviarImagem);

        auto enviarDocumento = [cliente](const std::vector<Value> &argumentos) -> Value {
            if (argumentos.size() < 2 || argumentos.size() > 3)
                throw std::runtime_error("mensagem.enviarDocumento espera destinatario, URL e nome opcional.");
            std::string media = "{\"link\":\"" + escaparJson(argumentos[1].toString()) + "\"";
            if (argumentos.size() == 3) media += ",\"filename\":\"" + escaparJson(argumentos[2].toString()) + "\"";
            media += "}";
            const std::string json = "{\"messaging_product\":\"whatsapp\",\"to\":\"" +
                escaparJson(argumentos[0].toString()) + "\",\"type\":\"document\",\"document\":" + media + "}";
            return enviarCloudApi(cliente, json);
        };
        mensagem->definirNativo("enviarDocumento", enviarDocumento);
        mensagem->definirNativo("sendDocument", enviarDocumento);

        auto enviarTemplate = [cliente](const std::vector<Value> &argumentos) -> Value {
            if (argumentos.size() != 3)
                throw std::runtime_error("mensagem.enviarTemplate espera destinatario, nome e idioma.");
            const std::string json = "{\"messaging_product\":\"whatsapp\",\"to\":\"" +
                escaparJson(argumentos[0].toString()) + "\",\"type\":\"template\",\"template\":{\"name\":\"" +
                escaparJson(argumentos[1].toString()) + "\",\"language\":{\"code\":\"" +
                escaparJson(argumentos[2].toString()) + "\"}}}";
            return enviarCloudApi(cliente, json);
        };
        mensagem->definirNativo("enviarTemplate", enviarTemplate);
        mensagem->definirNativo("sendTemplate", enviarTemplate);

        auto requisitar = [cliente](const std::vector<Value> &argumentos) -> Value {
            if (argumentos.size() != 1)
                throw std::runtime_error("whatsapp.requisitar espera um objeto ou JSON de mensagem.");
            const std::string json = argumentos[0].tipo == ValueType::OBJECT
                ? argumentos[0].toJson()
                : argumentos[0].toString();
            return enviarCloudApi(cliente, json);
        };
        modulo->definirNativo("requisitar", requisitar);
        modulo->definirNativo("request", requisitar);
        modulo->definir("mensagem", Value::fromModule(mensagem));
        modulo->definir("message", Value::fromModule(mensagem));
        return modulo;
    }
}

Module *WhatsAppModule::criar()
{
    auto *raiz = new Module("whatsapp");
    const auto estado = std::make_shared<EstadoWhatsApp>();
    auto criarCliente = [estado](const std::vector<Value> &argumentos) -> Value {
        if (argumentos.size() != 1)
            throw std::runtime_error("whatsapp.criar espera um objeto de configuracao.");
        auto cliente = std::make_shared<ClienteWhatsApp>();
        cliente->id = estado->clientes.empty() ? 1 : estado->clientes.back()->id + 1;
        cliente->token = campo(argumentos[0], {"token", "accessToken"}, true);
        cliente->phoneNumberId = campo(argumentos[0], {"phoneNumberId", "numeroId", "phone_id"}, true);
        cliente->versao = campo(argumentos[0], {"versao", "version", "apiVersion"}, true);
        cliente->nome = campo(argumentos[0], {"nome", "name"});
        if (cliente->nome.empty()) cliente->nome = "whatsapp-" + std::to_string(cliente->id);
        cliente->baseUrl = limparBarraFinal(campo(argumentos[0], {"baseUrl", "urlBase"}));
        if (cliente->baseUrl.empty()) cliente->baseUrl = "https://graph.facebook.com";
        if (cliente->versao.find('/') != std::string::npos || cliente->phoneNumberId.find('/') != std::string::npos)
            throw std::runtime_error("versao e phoneNumberId nao podem conter '/'.");
        cliente->modulo = criarModuloCliente(cliente);
        estado->clientes.push_back(cliente);
        estado->atual = cliente;
        return Value::fromModule(cliente->modulo);
    };

    raiz->definirNativo("criar", criarCliente);
    raiz->definirNativo("create", criarCliente);
    raiz->definirNativo("configurar", criarCliente);
    raiz->definirNativo("configure", criarCliente);
    raiz->definirNativo("conectar", criarCliente);
    raiz->definirNativo("connect", criarCliente);
    raiz->definirNativo("adicionar", criarCliente);
    raiz->definirNativo("add", criarCliente);

    auto selecionar = [estado](const std::vector<Value> &argumentos) -> Value {
        if (argumentos.size() != 1) throw std::runtime_error("whatsapp.selecionar espera id ou nome.");
        estado->atual = localizar(estado, argumentos[0]);
        return Value::fromModule(estado->atual->modulo);
    };
    raiz->definirNativo("selecionar", selecionar);
    raiz->definirNativo("select", selecionar);

    auto listar = [estado](const std::vector<Value> &argumentos) -> Value {
        if (!argumentos.empty()) throw std::runtime_error("whatsapp.listar nao recebe argumentos.");
        auto *lista = new List();
        for (const auto &cliente : estado->clientes) lista->adicionar(Value::fromModule(cliente->modulo));
        return Value::fromLista(lista);
    };
    raiz->definirNativo("listar", listar);
    raiz->definirNativo("list", listar);

    auto atual = [estado](const std::vector<Value> &argumentos) -> Value {
        if (!argumentos.empty()) throw std::runtime_error("whatsapp.atual nao recebe argumentos.");
        if (!estado->atual) throw std::runtime_error("Nenhum cliente WhatsApp configurado.");
        return Value::fromModule(estado->atual->modulo);
    };
    raiz->definirNativo("atual", atual);
    raiz->definirNativo("current", atual);

    auto remover = [estado](const std::vector<Value> &argumentos) -> Value {
        if (argumentos.size() != 1) throw std::runtime_error("whatsapp.remover espera id ou nome.");
        const auto cliente = localizar(estado, argumentos[0]);
        estado->clientes.erase(std::remove(estado->clientes.begin(), estado->clientes.end(), cliente), estado->clientes.end());
        if (estado->atual == cliente) estado->atual = estado->clientes.empty() ? nullptr : estado->clientes.front();
        return Value::null();
    };
    raiz->definirNativo("remover", remover);
    raiz->definirNativo("remove", remover);
    return raiz;
}
