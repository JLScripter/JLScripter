#include "std/xml/xml_module.hpp"

#include "std/common/module_utils.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/object.hpp"

#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace
{
std::string aparar(const std::string &texto)
{
    std::size_t inicio = 0;
    while (inicio < texto.size() && std::isspace(static_cast<unsigned char>(texto[inicio]))) ++inicio;
    std::size_t fim = texto.size();
    while (fim > inicio && std::isspace(static_cast<unsigned char>(texto[fim - 1]))) --fim;
    return texto.substr(inicio, fim - inicio);
}

void adicionarUtf8(std::string &saida, unsigned int codigo)
{
    const bool permitidoXml10 = codigo == 0x09 || codigo == 0x0A || codigo == 0x0D ||
                                (codigo >= 0x20 && codigo <= 0xD7FF) ||
                                (codigo >= 0xE000 && codigo <= 0xFFFD) ||
                                (codigo >= 0x10000 && codigo <= 0x10FFFF);
    if (!permitidoXml10)
        throw std::runtime_error("#xml.parse encontrou caractere numérico proibido pelo XML 1.0.");
    if (codigo <= 0x7f) saida.push_back(static_cast<char>(codigo));
    else if (codigo <= 0x7ff)
    {
        saida.push_back(static_cast<char>(0xc0 | (codigo >> 6)));
        saida.push_back(static_cast<char>(0x80 | (codigo & 0x3f)));
    }
    else if (codigo <= 0xffff)
    {
        saida.push_back(static_cast<char>(0xe0 | (codigo >> 12)));
        saida.push_back(static_cast<char>(0x80 | ((codigo >> 6) & 0x3f)));
        saida.push_back(static_cast<char>(0x80 | (codigo & 0x3f)));
    }
    else if (codigo <= 0x10ffff)
    {
        saida.push_back(static_cast<char>(0xf0 | (codigo >> 18)));
        saida.push_back(static_cast<char>(0x80 | ((codigo >> 12) & 0x3f)));
        saida.push_back(static_cast<char>(0x80 | ((codigo >> 6) & 0x3f)));
        saida.push_back(static_cast<char>(0x80 | (codigo & 0x3f)));
    }
    else throw std::runtime_error("#xml.parse encontrou entidade numerica invalida.");
}

std::string decodificarEntidades(const std::string &texto)
{
    std::string saida;
    for (std::size_t i = 0; i < texto.size(); ++i)
    {
        if (texto[i] != '&') { saida.push_back(texto[i]); continue; }
        const auto fim = texto.find(';', i + 1);
        if (fim == std::string::npos) throw std::runtime_error("#xml.parse encontrou entidade sem ';'.");
        const std::string entidade = texto.substr(i + 1, fim - i - 1);
        if (entidade == "amp") saida.push_back('&');
        else if (entidade == "lt") saida.push_back('<');
        else if (entidade == "gt") saida.push_back('>');
        else if (entidade == "quot") saida.push_back('"');
        else if (entidade == "apos") saida.push_back('\'');
        else if (!entidade.empty() && entidade[0] == '#')
        {
            try
            {
                const bool hexadecimal = entidade.size() > 2 && (entidade[1] == 'x' || entidade[1] == 'X');
                const auto valor = std::stoul(entidade.substr(hexadecimal ? 2 : 1), nullptr, hexadecimal ? 16 : 10);
                adicionarUtf8(saida, static_cast<unsigned int>(valor));
            }
            catch (const std::exception &) { throw std::runtime_error("#xml.parse encontrou entidade numerica invalida: &" + entidade + ";"); }
        }
        else throw std::runtime_error("#xml.parse nao permite entidade XML desconhecida: &" + entidade + ";");
        i = fim;
    }
    return saida;
}

class ParserXml
{
    const std::string &fonte;
    std::size_t pos = 0;

    bool comeca(const std::string &trecho) const { return fonte.compare(pos, trecho.size(), trecho) == 0; }
    void espacos() { while (pos < fonte.size() && std::isspace(static_cast<unsigned char>(fonte[pos]))) ++pos; }
    void exigir(char esperado)
    {
        if (pos >= fonte.size() || fonte[pos] != esperado)
            throw std::runtime_error(std::string("#xml.parse esperava '") + esperado + "' na posicao " + std::to_string(pos) + ".");
        ++pos;
    }
    std::string nome()
    {
        const std::size_t inicio = pos;
        if (pos >= fonte.size() || !(std::isalpha(static_cast<unsigned char>(fonte[pos])) || fonte[pos] == '_' || fonte[pos] == ':'))
            throw std::runtime_error("#xml.parse encontrou nome de elemento invalido na posicao " + std::to_string(pos) + ".");
        while (pos < fonte.size())
        {
            const unsigned char c = static_cast<unsigned char>(fonte[pos]);
            if (!(std::isalnum(c) || c == '_' || c == '-' || c == '.' || c == ':')) break;
            ++pos;
        }
        return fonte.substr(inicio, pos - inicio);
    }
    std::string valorAtributo()
    {
        if (pos >= fonte.size() || (fonte[pos] != '"' && fonte[pos] != '\''))
            throw std::runtime_error("#xml.parse esperava valor de atributo entre aspas.");
        const char aspas = fonte[pos++];
        const auto fim = fonte.find(aspas, pos);
        if (fim == std::string::npos) throw std::runtime_error("#xml.parse encontrou atributo sem fechamento.");
        const std::string valor = decodificarEntidades(fonte.substr(pos, fim - pos));
        pos = fim + 1;
        return valor;
    }
    void ignorarComentario()
    {
        const auto fim = fonte.find("-->", pos + 4);
        if (fim == std::string::npos) throw std::runtime_error("#xml.parse encontrou comentario sem fechamento.");
        pos = fim + 3;
    }
    void ignorarInstrucao()
    {
        const auto fim = fonte.find("?>", pos + 2);
        if (fim == std::string::npos) throw std::runtime_error("#xml.parse encontrou instrucao sem fechamento.");
        pos = fim + 2;
    }
    void adicionarFilho(Object *objeto, const std::string &chave, const Value &valor)
    {
        if (!objeto->existe(chave)) { objeto->definir(chave, valor); return; }
        Value atual = objeto->obter(chave);
        if (atual.tipo == ValueType::LISTA) atual.lista->adicionar(valor);
        else
        {
            auto *lista = new List();
            lista->adicionar(atual);
            lista->adicionar(valor);
            objeto->atribuir(chave, Value::fromLista(lista));
        }
    }

    std::pair<std::string, Value> elemento()
    {
        exigir('<');
        const std::string tag = nome();
        auto *atributos = new Object();
        while (true)
        {
            espacos();
            if (comeca("/>") || comeca(">")) break;
            const std::string chave = nome();
            espacos(); exigir('='); espacos();
            atributos->definir(chave, Value::fromString(valorAtributo()));
        }
        if (comeca("/>"))
        {
            pos += 2;
            if (atributos->tamanho() == 0) return {tag, Value::fromString("")};
            auto *vazio = new Object();
            vazio->definir("@atributos", Value::fromObject(atributos));
            return {tag, Value::fromObject(vazio)};
        }
        exigir('>');

        auto *conteudo = new Object();
        if (atributos->tamanho() > 0) conteudo->definir("@atributos", Value::fromObject(atributos));
        std::string texto;
        bool possuiFilhos = false;
        while (pos < fonte.size())
        {
            if (comeca("</"))
            {
                pos += 2;
                const std::string fechamento = nome();
                espacos(); exigir('>');
                if (fechamento != tag) throw std::runtime_error("#xml.parse: fechamento </" + fechamento + "> nao corresponde a <" + tag + ">.");
                const std::string textoLimpo = aparar(decodificarEntidades(texto));
                if (!possuiFilhos && atributos->tamanho() == 0) return {tag, Value::fromString(textoLimpo)};
                if (!textoLimpo.empty()) conteudo->definir("#texto", Value::fromString(textoLimpo));
                return {tag, Value::fromObject(conteudo)};
            }
            if (comeca("<!--")) { ignorarComentario(); continue; }
            if (comeca("<![CDATA["))
            {
                const auto fim = fonte.find("]]>", pos + 9);
                if (fim == std::string::npos) throw std::runtime_error("#xml.parse encontrou CDATA sem fechamento.");
                texto += fonte.substr(pos + 9, fim - pos - 9);
                pos = fim + 3;
                continue;
            }
            if (fonte[pos] == '<')
            {
                auto filho = elemento();
                adicionarFilho(conteudo, filho.first, filho.second);
                possuiFilhos = true;
                continue;
            }
            const auto proximo = fonte.find('<', pos);
            texto += fonte.substr(pos, proximo == std::string::npos ? fonte.size() - pos : proximo - pos);
            pos = proximo == std::string::npos ? fonte.size() : proximo;
        }
        throw std::runtime_error("#xml.parse encontrou elemento <" + tag + "> sem fechamento.");
    }

public:
    explicit ParserXml(const std::string &texto) : fonte(texto) {}
    Value parsear()
    {
        if (fonte.find("<!DOCTYPE") != std::string::npos || fonte.find("<!ENTITY") != std::string::npos)
            throw std::runtime_error("#xml.parse bloqueou DTD/entidade externa por seguranca.");
        espacos();
        if (comeca("<?")) { ignorarInstrucao(); espacos(); }
        while (comeca("<!--")) { ignorarComentario(); espacos(); }
        auto raiz = elemento();
        espacos();
        if (pos != fonte.size()) throw std::runtime_error("#xml.parse encontrou conteudo depois do elemento raiz.");
        auto *resultado = new Object();
        resultado->definir(raiz.first, raiz.second);
        return Value::fromObject(resultado);
    }
};

std::string escapar(const std::string &texto, bool atributo = false)
{
    std::string saida;
    for (char c : texto)
    {
        switch (c)
        {
        case '&': saida += "&amp;"; break;
        case '<': saida += "&lt;"; break;
        case '>': saida += "&gt;"; break;
        case '"': saida += atributo ? "&quot;" : "\""; break;
        case '\'': saida += atributo ? "&apos;" : "'"; break;
        default: saida.push_back(c);
        }
    }
    return saida;
}

bool nomeXmlValido(const std::string &nome)
{
    if (nome.empty() || !(std::isalpha(static_cast<unsigned char>(nome[0])) || nome[0] == '_' || nome[0] == ':')) return false;
    for (unsigned char c : nome)
        if (!(std::isalnum(c) || c == '_' || c == '-' || c == '.' || c == ':')) return false;
    return true;
}

std::string elementoXml(const std::string &nome, const Value &valor, int nivel);

std::string recuo(int nivel) { return std::string(static_cast<std::size_t>(nivel * 2), ' '); }

std::string elementoXml(const std::string &nome, const Value &valor, int nivel)
{
    if (!nomeXmlValido(nome) || nome == "@atributos" || nome == "#texto")
        throw std::runtime_error("#xml.criar recebeu nome XML invalido: " + nome);
    if (valor.tipo == ValueType::LISTA)
    {
        std::string saida;
        for (const auto &item : valor.lista->valores) saida += elementoXml(nome, item, nivel);
        return saida;
    }

    std::string atributos;
    std::string corpo;
    bool possuiElementos = false;
    if (valor.tipo == ValueType::OBJECT)
    {
        if (valor.objeto->existe("@atributos"))
        {
            Value attrs = valor.objeto->obter("@atributos");
            if (attrs.tipo != ValueType::OBJECT) throw std::runtime_error("#xml.criar exige objeto em '@atributos'.");
            for (const auto &chave : attrs.objeto->ordem())
            {
                if (!nomeXmlValido(chave)) throw std::runtime_error("#xml.criar recebeu atributo invalido: " + chave);
                atributos += " " + chave + "=\"" + escapar(attrs.objeto->obter(chave).toString(), true) + "\"";
            }
        }
        if (valor.objeto->existe("#texto")) corpo += escapar(valor.objeto->obter("#texto").toString());
        for (const auto &chave : valor.objeto->ordem())
        {
            if (chave == "@atributos" || chave == "#texto") continue;
            if (!possuiElementos && corpo.empty()) corpo += "\n";
            corpo += elementoXml(chave, valor.objeto->obter(chave), nivel + 1);
            possuiElementos = true;
        }
    }
    else if (valor.tipo != ValueType::NULL_VALUE) corpo = escapar(valor.toString());

    const std::string indentacao = recuo(nivel);
    if (corpo.empty()) return indentacao + "<" + nome + atributos + "/>\n";
    if (possuiElementos) return indentacao + "<" + nome + atributos + ">" + corpo + indentacao + "</" + nome + ">\n";
    return indentacao + "<" + nome + atributos + ">" + corpo + "</" + nome + ">\n";
}

std::string criarXml(const Value &valor)
{
    if (valor.tipo != ValueType::OBJECT || valor.objeto->tamanho() != 1)
        throw std::runtime_error("#xml.criar exige objeto com exatamente um elemento raiz.");
    const std::string &raiz = valor.objeto->ordem().front();
    return elementoXml(raiz, valor.objeto->obter(raiz), 0);
}
}

Module *XmlModule::criar()
{
    auto *xml = new Module("xml");
    xml->definirNativo("parse", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "xml.parse");
        const std::string fonte = ModuleUtils::texto(a, 0, "xml.parse");
        return ParserXml(fonte).parsear();
    });
    xml->definirNativo("ler", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "xml.ler");
        const std::string caminho = ModuleUtils::texto(a, 0, "xml.ler");
        std::ifstream arquivo(caminho, std::ios::binary);
        if (!arquivo) throw std::runtime_error("Arquivo nao encontrado: " + caminho + " (#xml.ler)");
        std::ostringstream conteudo;
        conteudo << arquivo.rdbuf();
        return ParserXml(conteudo.str()).parsear();
    });
    xml->definirNativo("criar", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "xml.criar");
        return Value::fromString(criarXml(a[0]));
    });
    xml->definirNativo("salvar", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 2, 2, "xml.salvar");
        const std::filesystem::path caminho(ModuleUtils::texto(a, 0, "xml.salvar"));
        if (!caminho.parent_path().empty()) std::filesystem::create_directories(caminho.parent_path());
        const std::string conteudo = a[1].tipo == ValueType::STRING ? a[1].texto : criarXml(a[1]);
        std::ofstream arquivo(caminho, std::ios::binary | std::ios::trunc);
        if (!arquivo) throw std::runtime_error("#xml.salvar nao conseguiu abrir: " + caminho.string());
        arquivo.write(conteudo.data(), static_cast<std::streamsize>(conteudo.size()));
        if (!arquivo) throw std::runtime_error("#xml.salvar falhou ao escrever: " + caminho.string());
        return Value::fromBoolean(true);
    });
    xml->definirAliasNativo("read", "ler");
    xml->definirAliasNativo("create", "criar");
    xml->definirAliasNativo("save", "salvar");
    return xml;
}
