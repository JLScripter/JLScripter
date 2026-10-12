#include "std/mobile/android_device.hpp"

#include "std/connector/adb_adapter.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include "runtime/core/value.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

namespace
{
    std::string aparar(std::string texto)
    {
        while (!texto.empty() && std::isspace(static_cast<unsigned char>(texto.back())))
            texto.pop_back();
        size_t inicio = 0;
        while (inicio < texto.size() && std::isspace(static_cast<unsigned char>(texto[inicio])))
            ++inicio;
        return texto.substr(inicio);
    }

    std::vector<std::string> separar(const std::string &linha)
    {
        std::istringstream entrada(linha);
        std::vector<std::string> campos;
        std::string campo;
        while (entrada >> campo)
            campos.push_back(campo);
        return campos;
    }

    bool numeroInteiro(const std::string &texto)
    {
        return !texto.empty() && std::all_of(texto.begin(), texto.end(), [](unsigned char c)
                                             { return std::isdigit(c); });
    }

    std::unordered_map<std::string, std::string> paresDoAndroid(const std::string &texto)
    {
        std::unordered_map<std::string, std::string> resultado;
        std::istringstream linhas(texto);
        std::string linha;
        while (std::getline(linhas, linha))
        {
            const size_t separador = linha.find(':');
            if (separador == std::string::npos)
                continue;
            resultado[aparar(linha.substr(0, separador))] = aparar(linha.substr(separador + 1));
        }
        return resultado;
    }

    std::string extrairIp(const std::string &texto)
    {
        const std::string prefixo = "src ";
        const size_t inicio = texto.find(prefixo);
        if (inicio == std::string::npos)
            return {};
        const size_t valorInicio = inicio + prefixo.size();
        const size_t fim = texto.find_first_of(" \r\n\t", valorInicio);
        return texto.substr(valorInicio, fim == std::string::npos ? std::string::npos : fim - valorInicio);
    }
}

AndroidDevice::AndroidDevice(std::shared_ptr<Connection> conexaoRecebida)
    : MobileDevice("mobile_android", std::move(conexaoRecebida))
{
}

std::string AndroidDevice::consultarTexto(
    const std::vector<std::string> &argumentos, const std::string &recurso) const
{
    if (!conexao || conexao->encerrada())
        throw std::runtime_error("Conexão encerrada ao consultar " + recurso + ".");
    const ConnectionState estado = conexao->estadoAtual();
    if (estado == ConnectionState::UNAUTHORIZED)
        throw std::runtime_error("Dispositivo Android não autorizado. Confirme a chave de depuração USB no aparelho.");
    if (estado != ConnectionState::CONNECTED)
        throw std::runtime_error("Dispositivo Android desconectado ou indisponível ao consultar " + recurso + ". Estado: " + nomeEstado(estado) + ".");
    const auto adb = conexao->adb();
    if (!adb || !adb->disponivel())
        throw std::runtime_error("ADB indisponível para consultar " + recurso + ".");

    const auto resultado = adb->executarNoDispositivo(
        conexao->identificadorAtual(), argumentos, conexao->timeout());
    if (resultado.timedOut)
        throw std::runtime_error("Timeout ao consultar " + recurso + " no Android.");
    if (!resultado.iniciado || resultado.exitCode != 0)
        throw std::runtime_error("Falha do ADB ao consultar " + recurso + ": " +
                                 aparar(resultado.stderrText + " " + resultado.erro));
    const std::string texto = aparar(resultado.stdoutText);
    if (texto.empty())
        throw std::runtime_error("Informação não suportada pelo dispositivo/transporte: " + recurso + ".");
    return texto;
}

Value AndroidDevice::bateria(bool ingles) const
{
    const auto campos = paresDoAndroid(consultarTexto({"shell", "dumpsys", "battery"}, "bateria"));
    auto *objeto = new Object();
    const auto nivel = campos.find("level");
    if (nivel != campos.end() && numeroInteiro(nivel->second))
        objeto->definir(ingles ? "level" : "nivel", Value::fromNumber(std::stod(nivel->second)));
    const auto status = campos.find("status");
    if (status != campos.end() && numeroInteiro(status->second))
    {
        const int codigo = std::stoi(status->second);
        objeto->definir(ingles ? "charging" : "carregando", Value::fromBoolean(codigo == 2 || codigo == 5));
        static const std::unordered_map<int, std::pair<std::string, std::string>> estados = {
            {1, {"desconhecido", "unknown"}}, {2, {"carregando", "charging"}},
            {3, {"descarregando", "discharging"}}, {4, {"sem_carregar", "not_charging"}},
            {5, {"cheia", "full"}}};
        const auto encontrado = estados.find(codigo);
        objeto->definir("status", Value::fromString(encontrado == estados.end()
                                                         ? (ingles ? "unknown" : "desconhecido")
                                                         : (ingles ? encontrado->second.second : encontrado->second.first)));
    }
    const auto temperatura = campos.find("temperature");
    if (temperatura != campos.end() && numeroInteiro(temperatura->second))
        objeto->definir(ingles ? "temperature" : "temperatura", Value::fromNumber(std::stod(temperatura->second) / 10.0));
    if (objeto->tamanho() == 0)
        throw std::runtime_error("Informação não suportada pelo dispositivo/transporte: bateria.");
    return Value::fromObject(objeto);
}

Value AndroidDevice::armazenamento(bool ingles) const
{
    const std::string texto = consultarTexto({"shell", "df", "-k", "/data"}, "armazenamento");
    std::istringstream linhas(texto);
    std::string linha, ultima;
    while (std::getline(linhas, linha))
        if (!aparar(linha).empty())
            ultima = linha;
    const auto campos = separar(ultima);
    if (campos.size() < 4 || !numeroInteiro(campos[1]) || !numeroInteiro(campos[2]) || !numeroInteiro(campos[3]))
        throw std::runtime_error("Formato de armazenamento não reconhecido no dispositivo Android.");
    auto *objeto = new Object();
    objeto->definir("total", Value::fromNumber(std::stod(campos[1]) * 1024.0));
    objeto->definir(ingles ? "used" : "usado", Value::fromNumber(std::stod(campos[2]) * 1024.0));
    objeto->definir(ingles ? "free" : "livre", Value::fromNumber(std::stod(campos[3]) * 1024.0));
    objeto->definir(ingles ? "unit" : "unidade", Value::fromString("bytes"));
    return Value::fromObject(objeto);
}

Value AndroidDevice::memoria(bool ingles) const
{
    const auto campos = paresDoAndroid(consultarTexto({"shell", "cat", "/proc/meminfo"}, "memória RAM"));
    auto lerKb = [&](const std::string &nome) -> double
    {
        const auto item = campos.find(nome);
        if (item == campos.end())
            return -1;
        const auto partes = separar(item->second);
        return partes.empty() || !numeroInteiro(partes[0]) ? -1 : std::stod(partes[0]);
    };
    const double totalKb = lerKb("MemTotal");
    double livreKb = lerKb("MemAvailable");
    if (livreKb < 0)
        livreKb = lerKb("MemFree");
    if (totalKb < 0 || livreKb < 0)
        throw std::runtime_error("Formato de memória RAM não reconhecido no dispositivo Android.");
    auto *objeto = new Object();
    objeto->definir("total", Value::fromNumber(totalKb * 1024.0));
    objeto->definir(ingles ? "used" : "usada", Value::fromNumber((totalKb - livreKb) * 1024.0));
    objeto->definir(ingles ? "free" : "livre", Value::fromNumber(livreKb * 1024.0));
    objeto->definir(ingles ? "unit" : "unidade", Value::fromString("bytes"));
    return Value::fromObject(objeto);
}

bool AndroidDevice::possuiMetodo(const std::string &nome) const
{
    static const std::unordered_set<std::string> metodos = {
        "marca", "brand", "modelo", "model", "sistema", "system",
        "versao", "version", "bateria", "battery", "armazenamento", "storage",
        "memoria", "memory", "cpu", "ip", "estado", "state",
        "capacidades", "capabilities", "estatisticas", "stats"};
    return metodos.count(nome) != 0;
}

Value AndroidDevice::capacidades(bool ingles) const
{
    auto *lista = new List();
    const std::vector<std::pair<std::string, std::function<void()>>> sondas = {
        {ingles ? "brand" : "marca", [&]
         { consultarTexto({"shell", "getprop", "ro.product.manufacturer"}, "marca"); }},
        {ingles ? "model" : "modelo", [&]
         { consultarTexto({"shell", "getprop", "ro.product.model"}, "modelo"); }},
        {ingles ? "system" : "sistema", [&]
         { consultarTexto({"shell", "getprop", "ro.build.version.release"}, "sistema"); }},
        {ingles ? "version" : "versao", [&]
         { consultarTexto({"shell", "getprop", "ro.build.version.release"}, "versão"); }},
        {ingles ? "battery" : "bateria", [&]
         { bateria(ingles); }},
        {ingles ? "storage" : "armazenamento", [&]
         { armazenamento(ingles); }},
        {ingles ? "memory" : "memoria", [&]
         { memoria(ingles); }},
        {"cpu", [&]
         { consultarTexto({"shell", "getprop", "ro.product.cpu.abi"}, "CPU"); }}};
    for (const auto &sonda : sondas)
    {
        try
        {
            sonda.second();
            lista->adicionar(Value::fromString(sonda.first));
        }
        catch (const std::exception &)
        {
        }
    }
    try
    {
        std::string endereco;
        try
        {
            endereco = consultarTexto({"shell", "getprop", "dhcp.wlan0.ipaddress"}, "IP");
        }
        catch (const std::exception &)
        {
            endereco = extrairIp(consultarTexto({"shell", "ip", "route"}, "IP"));
        }
        if (!endereco.empty())
            lista->adicionar(Value::fromString("ip"));
    }
    catch (const std::exception &)
    {
    }
    return Value::fromLista(lista);
}

Value AndroidDevice::estatisticas(bool ingles) const
{
    auto *objeto = new Object();
    auto *erros = new Object();
    const auto tentar = [&](const std::string &nome, const std::function<Value()> &obter)
    {
        try
        {
            objeto->definir(nome, obter());
        }
        catch (const std::exception &erro)
        {
            erros->definir(nome, Value::fromString(erro.what()));
        }
    };
    tentar(ingles ? "brand" : "marca", [&]
           { return Value::fromString(consultarTexto({"shell", "getprop", "ro.product.manufacturer"}, "marca")); });
    tentar(ingles ? "model" : "modelo", [&]
           { return Value::fromString(consultarTexto({"shell", "getprop", "ro.product.model"}, "modelo")); });
    tentar(ingles ? "system" : "sistema", [&]
           { consultarTexto({"shell", "getprop", "ro.build.version.release"}, "sistema"); return Value::fromString("Android"); });
    tentar(ingles ? "version" : "versao", [&]
           { return Value::fromString(consultarTexto({"shell", "getprop", "ro.build.version.release"}, "versão")); });
    tentar(ingles ? "battery" : "bateria", [&]
           { return bateria(ingles); });
    tentar(ingles ? "storage" : "armazenamento", [&]
           { return armazenamento(ingles); });
    tentar(ingles ? "memory" : "memoria", [&]
           { return memoria(ingles); });
    tentar("cpu", [&]
           { return Value::fromString(consultarTexto({"shell", "getprop", "ro.product.cpu.abi"}, "CPU")); });
    tentar("ip", [&]
           {
        try { return Value::fromString(consultarTexto({"shell", "getprop", "dhcp.wlan0.ipaddress"}, "IP")); }
        catch (const std::exception&) {
            const std::string endereco = extrairIp(consultarTexto({"shell", "ip", "route"}, "IP"));
            if (endereco.empty()) throw std::runtime_error("Informação não suportada pelo dispositivo/transporte: IP.");
            return Value::fromString(endereco);
        } });
    auto *dadosConexao = new Object();
    dadosConexao->definir(ingles ? "type" : "tipo", Value::fromString(nomeTransporte(conexao->transporte())));
    dadosConexao->definir(ingles ? "state" : "estado", Value::fromString(
        ingles ? nomeEstadoIngles(conexao->estadoAtual()) : nomeEstado(conexao->estadoAtual())));
    dadosConexao->definir(ingles ? "address" : "endereco", Value::fromString(conexao->enderecoAtual()));
    dadosConexao->definir(ingles ? "port" : "porta", Value::fromNumber(conexao->portaAtual()));
    objeto->definir(ingles ? "connection" : "conexao", Value::fromObject(dadosConexao));
    if (erros->tamanho() > 0)
        objeto->definir(ingles ? "errors" : "erros", Value::fromObject(erros));
    else
        delete erros;
    return Value::fromObject(objeto);
}

Value AndroidDevice::executarMetodo(const std::string &nome, const std::vector<Value> &argumentos)
{
    if (!argumentos.empty())
        throw std::runtime_error("O método mobile '" + nome + "' não recebe argumentos.");
    const bool ingles = nome == "brand" || nome == "model" || nome == "system" || nome == "version" ||
                        nome == "battery" || nome == "storage" || nome == "memory" || nome == "state" ||
                        nome == "capabilities" || nome == "stats";
    if (nome == "estado" || nome == "state")
        return Value::fromString(ingles ? nomeEstadoIngles(conexao->estadoAtual()) : nomeEstado(conexao->estadoAtual()));
    if (nome == "marca" || nome == "brand")
        return Value::fromString(consultarTexto({"shell", "getprop", "ro.product.manufacturer"}, "marca"));
    if (nome == "modelo" || nome == "model")
        return Value::fromString(consultarTexto({"shell", "getprop", "ro.product.model"}, "modelo"));
    if (nome == "sistema" || nome == "system")
    {
        consultarTexto({"shell", "getprop", "ro.build.version.release"}, "sistema");
        return Value::fromString("Android");
    }
    if (nome == "versao" || nome == "version")
        return Value::fromString(consultarTexto({"shell", "getprop", "ro.build.version.release"}, "versão"));
    if (nome == "bateria" || nome == "battery")
        return bateria(ingles);
    if (nome == "armazenamento" || nome == "storage")
        return armazenamento(ingles);
    if (nome == "memoria" || nome == "memory")
        return memoria(ingles);
    if (nome == "cpu")
        return Value::fromString(consultarTexto({"shell", "getprop", "ro.product.cpu.abi"}, "CPU"));
    if (nome == "ip")
    {
        try
        {
            return Value::fromString(consultarTexto({"shell", "getprop", "dhcp.wlan0.ipaddress"}, "IP"));
        }
        catch (const std::exception &)
        {
            const std::string endereco = extrairIp(consultarTexto({"shell", "ip", "route"}, "IP"));
            if (endereco.empty())
                throw std::runtime_error("Informação não suportada pelo dispositivo/transporte: IP.");
            return Value::fromString(endereco);
        }
    }
    if (nome == "capacidades" || nome == "capabilities")
        return capacidades(ingles);
    if (nome == "estatisticas" || nome == "stats")
        return estatisticas(ingles);
    throw std::runtime_error("Recurso mobile não suportado: " + nome + ".");
}
