#include "whatsapp_module.hpp"
#include "../../runtime/object.hpp"
#include "../../runtime/list.hpp"
#include <stdexcept>
#include <memory>
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <chrono>
#include <thread>

namespace
{
    Value indisponivel(const std::string &recurso) { throw std::runtime_error("WhatsApp: configure um conector oficial antes de usar '" + recurso + "'."); }
    Module *grupo(const std::string &nome, const std::vector<std::string> &metodos);
    struct Sessao
    {
        int id;
        std::string numero;
        std::string nome;
        std::string descricao;
        bool conectada = false;
        Module *modulo = nullptr;
    };
    std::vector<std::shared_ptr<Sessao>> sessoes;
    std::shared_ptr<Sessao> sessaoAtual;

    std::string escaparJson(const std::string &texto)
    {
        std::string resultado;
        for (const char caractere : texto)
        {
            switch (caractere)
            {
            case '\\':
                resultado += "\\\\";
                break;
            case '"':
                resultado += "\\\"";
                break;
            case '\n':
                resultado += "\\n";
                break;
            case '\r':
                resultado += "\\r";
                break;
            case '\t':
                resultado += "\\t";
                break;
            default:
                resultado += caractere;
                break;
            }
        }
        return resultado;
    }

    std::string base64(const std::string &entrada)
    {
        static constexpr char tabela[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string resultado;
        int acumulador = 0;
        int bits = -6;
        for (const unsigned char byte : entrada)
        {
            acumulador = (acumulador << 8) + byte;
            bits += 8;
            while (bits >= 0)
            {
                resultado.push_back(tabela[(acumulador >> bits) & 0x3F]);
                bits -= 6;
            }
        }
        if (bits > -6)
            resultado.push_back(tabela[((acumulador << 8) >> (bits + 8)) & 0x3F]);
        while (resultado.size() % 4)
            resultado.push_back('=');
        return resultado;
    }

    void enviarParaConector(const std::string &rota, const std::string &corpo)
    {
        const std::string dados = base64(corpo);
#ifdef _WIN32
        const std::string comando = "curl.exe -sS --fail-with-body -X POST http://127.0.0.1:3211" + rota +
                                    " -H \"Content-Type: text/plain\" --data-binary \"" + dados + "\" >NUL";
#else
        const std::string comando = "curl -sS --fail-with-body -X POST http://127.0.0.1:3211" + rota +
                                    " -H 'Content-Type: text/plain' --data-binary '" + dados + "' >/dev/null";
#endif
        if (std::system(comando.c_str()) != 0)
        {
            throw std::runtime_error("Nao foi possivel falar com o conector WhatsApp. Execute whatsapp.conectar(), aguarde o QR Code e conecte a sessao.");
        }
    }

    std::filesystem::path localizarConector()
    {
        auto pasta = std::filesystem::current_path();
        while (true)
        {
            const auto arquivo = pasta / "whatsapp-connector" / "server.mjs";
            if (std::filesystem::exists(arquivo))
                return arquivo;

            const auto acima = pasta.parent_path();
            if (acima == pasta)
                break;
            pasta = acima;
        }

        throw std::runtime_error(
            "Conector WhatsApp nao encontrado. Execute o programa dentro de um projeto JLScript que possua a pasta 'whatsapp-connector'.");
    }

    std::string campo(const Value &valor, const std::string &nome)
    {
        if (valor.tipo != ValueType::OBJECT || !valor.objeto)
            throw std::runtime_error("whatsapp.add espera um objeto de configuracao.");
        if (!valor.objeto->existe(nome))
            return "";
        return valor.objeto->obter(nome).toString();
    }
    std::shared_ptr<Sessao> localizar(const Value &chave)
    {
        for (const auto &sessao : sessoes)
        {
            if ((chave.tipo == ValueType::NUMBER && sessao->id == static_cast<int>(chave.numero)) ||
                (chave.tipo == ValueType::STRING && (sessao->nome == chave.texto || sessao->numero == chave.texto)))
                return sessao;
        }
        throw std::runtime_error("Sessao do WhatsApp nao encontrada.");
    }
    Module *criarSessao(const std::shared_ptr<Sessao> &sessao)
    {
        auto *modulo = new Module("whatsapp.session");
        modulo->definirNativo("info", [sessao](const std::vector<Value> &) -> Value
                              {
        auto* info = new Object(); info->definir("id", Value::fromNumber(sessao->id)); info->definir("numero", Value::fromString(sessao->numero));
        info->definir("nome", Value::fromString(sessao->nome)); info->definir("descricao", Value::fromString(sessao->descricao));
        info->definir("conectada", Value::fromBoolean(sessao->conectada)); return Value::fromObject(info); });
        auto *mensagens = grupo("whatsapp.session.mensagem", {"editar", "apagar", "responder"});
        auto enviar = [sessao](const std::vector<Value> &argumentos) -> Value
        {
            if (argumentos.empty() || argumentos.size() > 2)
                throw std::runtime_error("mensagem.enviar espera texto, ou numero e texto.");
            const std::string numero = argumentos.size() == 1 ? sessao->numero : argumentos[0].toString();
            const std::string texto = argumentos.size() == 1 ? argumentos[0].toString() : argumentos[1].toString();
            enviarParaConector("/messages", "{\"sessao\":\"" + escaparJson(sessao->nome) + "\",\"para\":\"" + escaparJson(numero) + "\",\"texto\":\"" + escaparJson(texto) + "\"}");
            return Value::fromString("Mensagem enviada para " + numero + ".");
        };
        mensagens->definirNativo("enviar", enviar);
        auto *messages = grupo("whatsapp.session.message", {"edit", "delete", "reply"});
        messages->definirNativo("send", enviar);
        modulo->definir("mensagem", Value::fromModule(mensagens));
        modulo->definir("message", Value::fromModule(messages));
        modulo->definir("grupo", Value::fromModule(grupo("whatsapp.session.grupo", {"criar", "listar", "adicionar", "remover"})));
        modulo->definir("group", Value::fromModule(grupo("whatsapp.session.group", {"create", "list", "add", "remove"})));
        modulo->definir("contato", Value::fromModule(grupo("whatsapp.session.contato", {"buscar", "salvar", "info"})));
        modulo->definir("contact", Value::fromModule(grupo("whatsapp.session.contact", {"search", "save", "info"})));
        return modulo;
    }
    Module *grupo(const std::string &nome, const std::vector<std::string> &metodos)
    {
        auto *modulo = new Module(nome);
        for (const auto &metodo : metodos)
            modulo->definirNativo(metodo, [nome, metodo](const std::vector<Value> &) -> Value
                                  { return indisponivel(nome + "." + metodo); });
        return modulo;
    }
    void adicionar(Module *raiz, const std::string &pt, const std::string &en, const std::vector<std::string> &a, const std::vector<std::string> &b)
    {
        raiz->definir(pt, Value::fromModule(grupo("whatsapp." + pt, a)));
        raiz->definir(en, Value::fromModule(grupo("whatsapp." + en, b)));
    }
}

Module *WhatsAppModule::criar()
{
    auto *raiz = new Module("whatsapp");
    auto adicionarSessao = [](const std::vector<Value> &argumentos) -> Value
    {
        if (argumentos.size() != 1)
            throw std::runtime_error("whatsapp.add espera um objeto com numero/name.");
        const std::string numero = campo(argumentos[0], "numero").empty() ? campo(argumentos[0], "number") : campo(argumentos[0], "numero");
        if (numero.empty())
            throw std::runtime_error("O campo 'numero' ou 'number' e obrigatorio.");
        auto sessao = std::make_shared<Sessao>();
        sessao->id = static_cast<int>(sessoes.size()) + 1;
        sessao->numero = numero;
        sessao->nome = campo(argumentos[0], "nome").empty() ? campo(argumentos[0], "name") : campo(argumentos[0], "nome");
        if (sessao->nome.empty())
            sessao->nome = sessao->numero;
        sessao->descricao = campo(argumentos[0], "descricao").empty() ? campo(argumentos[0], "description") : campo(argumentos[0], "descricao");
        sessao->modulo = criarSessao(sessao);
        sessoes.push_back(sessao);
        sessaoAtual = sessao;
        // Cria a sessao correspondente no conector. A primeira execucao exibira o QR Code.
        for (int tentativa = 0; tentativa < 20; ++tentativa)
        {
            try
            {
                enviarParaConector("/sessions", "{\"nome\":\"" + escaparJson(sessao->nome) + "\"}");
                break;
            }
            catch (const std::runtime_error &)
            {
                if (tentativa == 19)
                    throw;
                std::this_thread::sleep_for(std::chrono::milliseconds(300));
            }
        }
        return Value::fromModule(sessao->modulo);
    };
    raiz->definirNativo("adicionar", adicionarSessao);
    raiz->definirNativo("add", adicionarSessao);
    auto selecionar = [](const std::vector<Value> &argumentos) -> Value
    { if (argumentos.size() != 1) throw std::runtime_error("select espera indice, nome ou numero."); sessaoAtual = localizar(argumentos[0]); return Value::fromModule(sessaoAtual->modulo); };
    raiz->definirNativo("selecionar", selecionar);
    raiz->definirNativo("select", selecionar);
    raiz->definirNativo("trocar", selecionar);
    raiz->definirNativo("switch", selecionar);
    auto listar = [](const std::vector<Value> &) -> Value
    { auto* lista = new List(); for (const auto& s : sessoes) lista->adicionar(Value::fromModule(s->modulo)); return Value::fromLista(lista); };
    raiz->definirNativo("listar", listar);
    raiz->definirNativo("list", listar);
    raiz->definirNativo("atual", [](const std::vector<Value> &) -> Value
                        { if (!sessaoAtual) throw std::runtime_error("Nenhuma sessao ativa."); return Value::fromModule(sessaoAtual->modulo); });
    raiz->definirNativo("current", [](const std::vector<Value> &) -> Value
                        { if (!sessaoAtual) throw std::runtime_error("No active session."); return Value::fromModule(sessaoAtual->modulo); });
    auto remover = [](const std::vector<Value> &a) -> Value
    { if (a.size()!=1) throw std::runtime_error("remove espera uma sessao."); auto s=localizar(a[0]); sessoes.erase(std::remove(sessoes.begin(), sessoes.end(), s), sessoes.end()); if (sessaoAtual==s) sessaoAtual=sessoes.empty()?nullptr:sessoes.front(); return Value::null(); };
    raiz->definirNativo("remover", remover);
    raiz->definirNativo("remove", remover);
    auto conectar = [](const std::vector<Value> &) -> Value
    {
        const auto conector = localizarConector();
#ifdef _WIN32
        const std::string comando = "start \"JLS WhatsApp\" /B node \"" + conector.string() + "\"";
        const int resultado = std::system(comando.c_str());
#else
        const std::string comando = "node \"" + conector.string() + "\" >/dev/null 2>&1 &";
        const int resultado = std::system(comando.c_str());
#endif
        if (resultado != 0)
            throw std::runtime_error("Nao foi possivel iniciar o conector WhatsApp. Execute npm install em whatsapp-connector.");
        return Value::fromString("Conector iniciado: o navegador e o QR Code serao abertos automaticamente.");
    };
    raiz->definirNativo("conectar", conectar);
    raiz->definirNativo("connect", conectar);
    for (const auto &nome : {"desconectar", "status", "qrcode", "reconectar", "disconnect", "reconnect"})
        raiz->definirNativo(nome, [nome](const std::vector<Value> &) -> Value
                            { return indisponivel(std::string("whatsapp.") + nome); });
    adicionar(raiz, "mensagem", "message", {"enviar", "editar", "apagar", "encaminhar", "responder", "reagir", "ler", "buscar"}, {"send", "edit", "delete", "forward", "reply", "react", "read", "search"});
    adicionar(raiz, "contato", "contact", {"buscar", "salvar", "apagar", "bloquear", "desbloquear", "info"}, {"search", "save", "delete", "block", "unblock", "info"});
    adicionar(raiz, "grupo", "group", {"criar", "apagar", "listar", "entrar", "sair", "adicionar", "remover", "promover", "rebaixar", "info"}, {"create", "delete", "list", "join", "leave", "add", "remove", "promote", "demote", "info"});
    adicionar(raiz, "midia", "media", {"imagem", "video", "audio", "documento", "figura", "localizacao", "contato"}, {"image", "video", "audio", "document", "sticker", "location", "contact"});
    adicionar(raiz, "chamada", "call", {"iniciar", "encerrar", "recusar", "atender"}, {"start", "end", "reject", "answer"});
    adicionar(raiz, "filtro", "filter", {"grupo", "contato", "numero", "texto", "data"}, {"group", "contact", "number", "text", "date"});
    adicionar(raiz, "util", "utils", {"tempo", "id", "exportar", "importar", "backup"}, {"time", "id", "export", "import", "backup"});
    adicionar(raiz, "ao", "on", {"mensagem", "grupo", "entrada", "saida", "chamada", "status", "erro", "conectar", "desconectar"}, {"message", "group", "join", "leave", "call", "status", "error", "connect", "disconnect"});
    adicionar(raiz, "bot", "bot", {"iniciar", "parar", "pausar", "continuar", "respostaAutomatica", "comando", "menu"}, {"start", "stop", "pause", "resume", "autoReply", "command", "menu"});
    return raiz;
}
