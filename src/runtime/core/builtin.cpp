#include "runtime/core/builtin.hpp"

#include "std/console/console.hpp"
#include "network/http/server/api_functions.hpp"
#include "runtime/core/native_object.hpp"

#include <stdexcept>
#include <algorithm>
#include <cctype>
#include <optional>
#include <utility>

std::unordered_map<
    std::string,
    Builtin::Funcao>
    Builtin::funcoes;

namespace
{
class ChatPrompt final : public NativeObject
{
public:
    explicit ChatPrompt(std::string prompt) : NativeObject("chat_prompt"), prompt(std::move(prompt)) {}
    const std::string &read()
    {
        if (!answer) answer = Console::entrada(prompt);
        return *answer;
    }
    std::string representar() const override { return answer ? *answer : "[Chat: aguardando entrada]"; }
    std::string paraJson() const override { return answer ? Value::fromString(*answer).toJson() : "null"; }
private:
    std::string prompt;
    std::optional<std::string> answer;
};

std::string formatarPromptEntrada(std::string prompt)
{
    if (prompt.empty()) return prompt;
    const char ultimo = prompt.back();
    if (ultimo != ' ' && ultimo != '\t' && ultimo != ':' &&
        ultimo != '?' && ultimo != '!' && ultimo != '>')
        prompt += ':';
    if (prompt.back() != ' ' && prompt.back() != '\t') prompt += ' ';
    return prompt;
}
}

//==================================================
// Utilitário
//==================================================

void Builtin::verificarArgumentos(
    const std::vector<Value> &argumentos,
    size_t minimo)
{
    if (argumentos.size() < minimo)
    {
        throw std::runtime_error(
            "Quantidade de argumentos invalida.");
    }
}

//==================================================
// Inicialização
//==================================================

void Builtin::iniciar()
{
    if (!funcoes.empty())
        return;

    registrarConsole();
    registrarConversoes();
    registrarUtilidades();
    registrarAleatorio();
    registrarApi();
}

//==================================================
// Consulta
//==================================================

bool Builtin::existe(
    const std::string &nome)
{
    return funcoes.find(nome) != funcoes.end();
}

//==================================================
// Execução
//==================================================

Value Builtin::executar(
    const std::string &nome,
    const std::vector<Value> &argumentos)
{
    auto it = funcoes.find(nome);

    if (it == funcoes.end())
    {
        throw std::runtime_error(
            "Funcao nativa '" +
            nome +
            "' nao encontrada.");
    }

    return it->second(argumentos);
}

Value Builtin::executar(const std::string &nome, const CallArguments &argumentos)
{
    if (argumentos.hasNamed())
        throw std::runtime_error("ArgumentError: a função nativa '" + nome +
                                 "' não declara argumentos nomeados.");
    return executar(nome, argumentos.positional);
}

//==================================================
// Console
//==================================================

void Builtin::registrarConsole()
{
    // mostrar(...)
    auto mostrarFunc =
        [](const std::vector<Value> &argumentos)
    {
        for (size_t i = 0; i < argumentos.size(); i++)
        {
            // Funcao sem "retorne" explicito nao gera saida quando
            // passada a mostrar(): ex.: mostrar(test()) onde test()
            // apenas imprime algo internamente.
            if (argumentos[i].tipo == ValueType::VOID)
                continue;

            if (argumentos[i].tipo == ValueType::NATIVE_OBJECT &&
                argumentos[i].nativo && argumentos[i].nativo->tipo() == "chat_prompt")
            {
                auto prompt = std::dynamic_pointer_cast<ChatPrompt>(argumentos[i].nativo);
                if (prompt) Console::mostrar(prompt->read());
                continue;
            }

            Console::mostrar(
                argumentos[i].toString());

            if (i + 1 < argumentos.size())
            {
                Console::mostrar(" ");
            }
        }

        return Value::null();
    };

    funcoes["mostrar"] = mostrarFunc;
    funcoes["show"] = mostrarFunc;

    // chat() cria uma pergunta adiada. A leitura acontece somente quando o
    // valor for entregue a mostrar(), por exemplo: va nome = chat("Nome: ").
    auto chatFunc = [](const std::vector<Value> &argumentos)
    {
        const std::string prompt = argumentos.empty()
            ? ""
            : formatarPromptEntrada(argumentos[0].toString());
        return Value::fromNative(std::make_shared<ChatPrompt>(prompt));
    };

    funcoes["chat"] = chatFunc;
    funcoes["ler"] = [](const std::vector<Value> &argumentos)
    {
        const std::string prompt = argumentos.empty()
            ? ""
            : formatarPromptEntrada(argumentos[0].toString());
        return Value::fromString(Console::entrada(prompt));
    };

    // limpar()
    funcoes["limpar"] =
        [](const std::vector<Value> &)
    {
        Console::limpar();

        return Value::null();
    };

    // esperar()
    auto esperarFunc =
        [](const std::vector<Value> &argumentos)
    {
        if (argumentos.size() != 1)
            throw std::runtime_error("esperar()/wait() espera exatamente uma duração.");
        long long milissegundos = 0;
        if (argumentos[0].tipo == ValueType::DURATION) milissegundos = argumentos[0].duracaoMs;
        else if (argumentos[0].tipo == ValueType::NUMBER) milissegundos = static_cast<long long>(argumentos[0].numero);
        else throw std::runtime_error("esperar()/wait() espera uma duração, como 500 ms ou 2 segundos.");
        if (milissegundos < 0 || milissegundos > 2147483647LL)
            throw std::runtime_error("esperar()/wait() recebeu uma duração inválida.");
        Console::esperarMs(static_cast<int>(milissegundos));

        return Value::null();
    };

    funcoes["esperar"] = esperarFunc;
    funcoes["wait"] = esperarFunc;

    funcoes["pausar"] = [](const std::vector<Value>& argumentos) {
        Console::mostrar(argumentos.empty() ? "Pressione Enter para continuar..." : argumentos[0].toString());
        Console::entrada();
        return Value::null();
    };

    funcoes["titulo"] = [](const std::vector<Value>& argumentos) {
        Builtin::verificarArgumentos(argumentos, 1);
        Console::definirTitulo(argumentos[0].toString());
        return Value::null();
    };

    funcoes["mostrarErro"] = [](const std::vector<Value>& argumentos) { Builtin::verificarArgumentos(argumentos, 1); Console::erro(argumentos[0].toString()); return Value::null(); };
    funcoes["mostrarAviso"] = [](const std::vector<Value>& argumentos) { Builtin::verificarArgumentos(argumentos, 1); Console::aviso(argumentos[0].toString()); return Value::null(); };
    funcoes["mostrarSucesso"] = [](const std::vector<Value>& argumentos) { Builtin::verificarArgumentos(argumentos, 1); Console::sucesso(argumentos[0].toString()); return Value::null(); };
    funcoes["carregando"] = [](const std::vector<Value>& argumentos) { Console::info(argumentos.empty() ? "Carregando..." : argumentos[0].toString()); return Value::null(); };
    funcoes["progresso"] = [](const std::vector<Value>& argumentos) {
        Builtin::verificarArgumentos(argumentos, 2);
        const double total = argumentos[1].numero;
        if (total <= 0) throw std::runtime_error("progresso() exige total maior que zero.");
        const int percentual = static_cast<int>(std::max(0.0, std::min(100.0, argumentos[0].numero * 100.0 / total)));
        Console::info("Progresso: " + std::to_string(percentual) + "%");
        return Value::null();
    };

    auto confirmar = [](const std::vector<Value>& argumentos) {
        if (!argumentos.empty()) Console::mostrar(argumentos[0].toString() + " (s/n)");
        std::string resposta = Console::entrada();
        std::transform(resposta.begin(), resposta.end(), resposta.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return Value::fromBoolean(resposta == "s" || resposta == "sim" || resposta == "y" || resposta == "yes");
    };
    funcoes["confirmar"] = confirmar;
    funcoes["confirm"] = confirmar;
    funcoes["senha"] = [](const std::vector<Value>& argumentos) {
        return Value::fromString(Console::entrada(argumentos.empty() ? "" : argumentos[0].toString(), true));
    };
}

//==================================================
// Conversões
//==================================================

void Builtin::registrarConversoes()
{
    // str(valor)
    funcoes["str"] =
        [](const std::vector<Value> &argumentos)
    {
        if (argumentos.empty())
        {
            return Value::fromString("");
        }

        return Value::fromString(
            argumentos[0].toString());
    };

    // bool(valor)
    funcoes["bool"] =
        [](const std::vector<Value> &argumentos)
    {
        if (argumentos.empty())
        {
            return Value::fromBoolean(false);
        }

        return Value::fromBoolean(
            argumentos[0].verdadeiro());
    };

    // int(valor)
    funcoes["int"] =
        [](const std::vector<Value> &argumentos)
    {
        if (argumentos.empty())
        {
            return Value::fromNumber(0);
        }

        try
        {
            switch (argumentos[0].tipo)
            {
            case ValueType::NUMBER:
                return Value::fromNumber(
                    static_cast<int>(argumentos[0].numero));

            case ValueType::BOOLEAN:
                return Value::fromNumber(
                    argumentos[0].booleano ? 1 : 0);

            case ValueType::STRING:
                return Value::fromNumber(
                    std::stoi(argumentos[0].texto));

            default:
                return Value::fromNumber(0);
            }
        }
        catch (const std::exception &)
        {
            throw std::runtime_error(
                "Nao foi possivel converter para inteiro.");
        }
    };

    // float(valor)
    funcoes["float"] =
        [](const std::vector<Value> &argumentos)
    {
        if (argumentos.empty())
        {
            return Value::fromNumber(0);
        }

        try
        {
            switch (argumentos[0].tipo)
            {
            case ValueType::NUMBER:
                return Value::fromNumber(
                    argumentos[0].numero);

            case ValueType::BOOLEAN:
                return Value::fromNumber(
                    argumentos[0].booleano ? 1.0 : 0.0);

            case ValueType::STRING:
                return Value::fromNumber(
                    std::stod(argumentos[0].texto));

            default:
                return Value::fromNumber(0);
            }
        }
        catch (const std::exception &)
        {
            throw std::runtime_error(
                "Nao foi possivel converter para decimal.");
        }
    };
}
void Builtin::registrarUtilidades()
{
    // Funções utilitárias serão registradas aqui futuramente.
}

void Builtin::registrarAleatorio()
{
    // Funções de números aleatórios serão registradas aqui futuramente.
}

void Builtin::registrarApi()
{
    // api(url) é a forma nativa oficial para GET.
    // O cliente HTTP é capacidade nativa da linguagem (src/http/http_client)
    // e não depende do módulo #watch.
    funcoes["api"] = [](const std::vector<Value>& argumentos) {
        if (argumentos.size() != 1) throw std::runtime_error("api(url) espera uma URL HTTPS.");
        return consultarUrlValor(argumentos[0].toString());
    };

    // api.requisitar / requisitar() também ficam disponíveis globalmente.
    funcoes["requisitar"] = [](const std::vector<Value>& argumentos) {
        if (argumentos.size() < 2) throw std::runtime_error("requisitar(metodo, url[, corpo[, cabecalhos]]) espera ao menos 2 argumentos.");
        const std::string metodo = argumentos[0].toString();
        const std::string url = argumentos[1].toString();
        const Value corpo = argumentos.size() > 2 ? argumentos[2] : Value();
        const Value cabecalhos = argumentos.size() > 3 ? argumentos[3] : Value();
        return requisicaoValor(metodo, url, corpo, cabecalhos);
    };

    funcoes["criarApi"] = [](const std::vector<Value>& argumentos)
    {
        const int porta = argumentos.empty() ? 3000 : static_cast<int>(argumentos[0].numero);
        return criarApiValor(porta);
    };
}
