#include "std/json/json_parser.hpp"

#include "runtime/core/object.hpp"
#include "runtime/core/list.hpp"

#include <stdexcept>
#include <cctype>

namespace
{
    //==================================================
    // Parser recursivo descendente
    //==================================================

    class JsonLeitor
    {
    public:
        explicit JsonLeitor(const std::string &texto) : fonte(texto) {}

        Value ler()
        {
            ignorarEspacos();
            Value valor = lerValor();
            ignorarEspacos();
            if (posicao < fonte.size())
                falhar("conteudo extra apos o JSON");
            return valor;
        }

    private:
        const std::string &fonte;
        size_t posicao = 0;

        [[noreturn]] void falhar(const std::string &motivo) const
        {
            throw std::runtime_error("JSON invalido na posicao " + std::to_string(posicao) +
                                     " (" + motivo + ").");
        }

        void ignorarEspacos()
        {
            while (posicao < fonte.size() &&
                   (fonte[posicao] == ' ' || fonte[posicao] == '\t' ||
                    fonte[posicao] == '\n' || fonte[posicao] == '\r'))
            {
                ++posicao;
            }
        }

        char atual() const { return posicao < fonte.size() ? fonte[posicao] : '\0'; }

        bool consome(char esperado)
        {
            if (atual() == esperado)
            {
                ++posicao;
                return true;
            }
            return false;
        }

        void espera(char esperado, const std::string &motivo)
        {
            if (!consome(esperado))
                falhar("esperava '" + std::string(1, esperado) + "' " + motivo);
        }

        void esperaPalavra(const std::string &palavra)
        {
            if (fonte.compare(posicao, palavra.size(), palavra) != 0)
                falhar("esperava '" + palavra + "'");
            posicao += palavra.size();
        }

        Value lerValor()
        {
            const char c = atual();
            switch (c)
            {
            case '{': return lerObjeto();
            case '[': return lerArray();
            case '"': return Value::fromString(lerString());
            case 't': esperaPalavra("true"); return Value::fromBoolean(true);
            case 'f': esperaPalavra("false"); return Value::fromBoolean(false);
            case 'n': esperaPalavra("null"); return Value::null();
            default:
                if (c == '-' || (c >= '0' && c <= '9'))
                    return lerNumero();
                falhar("valor inesperado '" + std::string(1, c == '\0' ? '?' : c) + "'");
            }
        }

        Value lerObjeto()
        {
            espera('{', "para iniciar o objeto");
            auto *objeto = new Object();
            ignorarEspacos();
            if (consome('}'))
                return Value::fromObject(objeto);

            while (true)
            {
                ignorarEspacos();
                if (atual() != '"')
                    falhar("chaves do objeto precisam ser texto entre aspas");
                const std::string chave = lerString();
                ignorarEspacos();
                espera(':', "apos o nome da chave");
                ignorarEspacos();
                objeto->definir(chave, lerValor());
                ignorarEspacos();
                if (consome('}'))
                    break;
                espera(',', "entre as chaves do objeto");
            }
            return Value::fromObject(objeto);
        }

        Value lerArray()
        {
            espera('[', "para iniciar o array");
            auto *lista = new List();
            ignorarEspacos();
            if (consome(']'))
                return Value::fromLista(lista);

            while (true)
            {
                ignorarEspacos();
                lista->adicionar(lerValor());
                ignorarEspacos();
                if (consome(']'))
                    break;
                espera(',', "entre os itens do array");
            }
            return Value::fromLista(lista);
        }

        std::string lerString()
        {
            espera('"', "para iniciar o texto");
            std::string resultado;
            while (posicao < fonte.size())
            {
                const char c = fonte[posicao++];
                if (c == '"')
                    return resultado;
                if (c == '\\')
                {
                    if (posicao >= fonte.size())
                        break;
                    const char escape = fonte[posicao++];
                    switch (escape)
                    {
                    case '"': resultado += '"'; break;
                    case '\\': resultado += '\\'; break;
                    case '/': resultado += '/'; break;
                    case 'b': resultado += '\b'; break;
                    case 'f': resultado += '\f'; break;
                    case 'n': resultado += '\n'; break;
                    case 'r': resultado += '\r'; break;
                    case 't': resultado += '\t'; break;
                    case 'u':
                    {
                        if (posicao + 4 > fonte.size())
                            falhar("sequencia \\u incompleta");
                        const std::string hex = fonte.substr(posicao, 4);
                        unsigned int codigo = 0;
                        for (char h : hex)
                        {
                            codigo <<= 4;
                            if (h >= '0' && h <= '9') codigo += static_cast<unsigned int>(h - '0');
                            else if (h >= 'a' && h <= 'f') codigo += static_cast<unsigned int>(h - 'a' + 10);
                            else if (h >= 'A' && h <= 'F') codigo += static_cast<unsigned int>(h - 'A' + 10);
                            else falhar("sequencia \\u com hexadecimal invalido");
                        }
                        posicao += 4;
                        // Codifica como UTF-8 (inclui pares de substituicao).
                        if (codigo >= 0xD800 && codigo <= 0xDBFF && posicao + 6 <= fonte.size() &&
                            fonte[posicao] == '\\' && fonte[posicao + 1] == 'u')
                        {
                            const std::string hex2 = fonte.substr(posicao + 2, 4);
                            unsigned int baixo = 0;
                            bool valido = true;
                            for (char h : hex2)
                            {
                                baixo <<= 4;
                                if (h >= '0' && h <= '9') baixo += static_cast<unsigned int>(h - '0');
                                else if (h >= 'a' && h <= 'f') baixo += static_cast<unsigned int>(h - 'a' + 10);
                                else if (h >= 'A' && h <= 'F') baixo += static_cast<unsigned int>(h - 'A' + 10);
                                else { valido = false; break; }
                            }
                            if (valido && baixo >= 0xDC00 && baixo <= 0xDFFF)
                            {
                                codigo = 0x10000 + ((codigo - 0xD800) << 10) + (baixo - 0xDC00);
                                posicao += 6;
                            }
                        }
                        // UTF-8: 1 a 4 bytes.
                        if (codigo < 0x80)
                        {
                            resultado += static_cast<char>(codigo);
                        }
                        else if (codigo < 0x800)
                        {
                            resultado += static_cast<char>(0xC0 | (codigo >> 6));
                            resultado += static_cast<char>(0x80 | (codigo & 0x3F));
                        }
                        else if (codigo < 0x10000)
                        {
                            resultado += static_cast<char>(0xE0 | (codigo >> 12));
                            resultado += static_cast<char>(0x80 | ((codigo >> 6) & 0x3F));
                            resultado += static_cast<char>(0x80 | (codigo & 0x3F));
                        }
                        else
                        {
                            resultado += static_cast<char>(0xF0 | (codigo >> 18));
                            resultado += static_cast<char>(0x80 | ((codigo >> 12) & 0x3F));
                            resultado += static_cast<char>(0x80 | ((codigo >> 6) & 0x3F));
                            resultado += static_cast<char>(0x80 | (codigo & 0x3F));
                        }
                        break;
                    }
                    default:
                        falhar("escape invalido '\\" + std::string(1, escape) + "'");
                    }
                }
                else
                {
                    resultado += c;
                }
            }
            falhar("texto sem fechamento de aspas");
        }

        Value lerNumero()
        {
            const size_t inicio = posicao;
            if (atual() == '-')
                ++posicao;
            if (atual() == '0')
            {
                ++posicao;
            }
            else if (atual() >= '1' && atual() <= '9')
            {
                while (atual() >= '0' && atual() <= '9')
                    ++posicao;
            }
            else
            {
                falhar("numero invalido");
            }

            if (atual() == '.')
            {
                ++posicao;
                if (!(atual() >= '0' && atual() <= '9'))
                    falhar("numero com '.' sem casa decimal");
                while (atual() >= '0' && atual() <= '9')
                    ++posicao;
            }

            if (atual() == 'e' || atual() == 'E')
            {
                ++posicao;
                if (atual() == '+' || atual() == '-')
                    ++posicao;
                if (!(atual() >= '0' && atual() <= '9'))
                    falhar("expoente sem digito");
                while (atual() >= '0' && atual() <= '9')
                    ++posicao;
            }

            try
            {
                return Value::fromNumber(std::stod(fonte.substr(inicio, posicao - inicio)));
            }
            catch (...)
            {
                falhar("numero fora do intervalo aceito");
            }
        }
    };
} // namespace

//==================================================
// API publica
//==================================================

Value jsonParsear(const std::string &texto)
{
    JsonLeitor leitor(texto);
    return leitor.ler();
}

std::string jsonStringificar(const Value &valor)
{
    return valor.toJson();
}
