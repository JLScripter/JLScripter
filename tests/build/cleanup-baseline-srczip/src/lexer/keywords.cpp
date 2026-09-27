#include "keywords.hpp"

namespace Keywords
{

    const std::unordered_map<std::string, TokenType> tabela =
        {
            // ============================
            // Variáveis
            // ============================

            {"let", TokenType::LET},
            {"va", TokenType::VA},
            {"ins", TokenType::INS},
            {"api", TokenType::API_TIPO},

            // ============================
            // Tipos
            // ============================

            {"int", TokenType::INT},
            {"float", TokenType::FLOAT},
            {"str", TokenType::STR},
            {"bool", TokenType::BOOL},
            {"lista", TokenType::LISTA},

            // ============================
            // Valores
            // ============================

            {"true", TokenType::TRUE},
            {"false", TokenType::FALSE},
            {"null", TokenType::NULL_VALUE},

            // ============================
            // Funções
            // ============================

            {"func", TokenType::FUNC},
            {"retorne", TokenType::RETORNE},

            // ============================
            // Condições
            // ============================

            {"if", TokenType::IF},
            {"se", TokenType::IF},

            {"else", TokenType::ELSE},
            {"senao", TokenType::ELSE},

            {"switch", TokenType::SWITCH},
            {"escolha", TokenType::SWITCH},

            {"case", TokenType::CASE},
            {"caso", TokenType::CASE},

            {"default", TokenType::DEFAULT},
            {"padrao", TokenType::DEFAULT},

            // ============================
            // Loops
            // ============================

            {"while", TokenType::WHILE},
            {"enquanto", TokenType::WHILE},

            {"for", TokenType::FOR},
            {"para", TokenType::FOR},

            {"break", TokenType::BREAK},
            {"pare", TokenType::BREAK},

            {"continue", TokenType::CONTINUE},
            {"continuar", TokenType::CONTINUE},

            // ============================
            // Importação
            // ============================

            {"import", TokenType::IMPORT},
            {"importa", TokenType::IMPORT},
            {"importe", TokenType::IMPORT},
            {"as", TokenType::AS},
            {"info", TokenType::INFO},
            {"biblioteca", TokenType::BIBLIOTECA},
            {"usar", TokenType::USAR},
            {"base", TokenType::BASE},
            {"header", TokenType::HEADER},
            {"headers", TokenType::HEADER},
            {"apelido", TokenType::APELIDO},
            {"class", TokenType::CLASS},
            {"privado", TokenType::PRIVADO},

            // ============================
            // Biblioteca padrão
            // ============================

            {"mostrar", TokenType::MOSTRAR},
            {"chat", TokenType::CHAT}};

    bool existe(const std::string &palavra)
    {
        return tabela.find(palavra) != tabela.end();
    }

    TokenType obter(const std::string &palavra)
    {
        auto it = tabela.find(palavra);

        if (it != tabela.end())
            return it->second;

        return TokenType::IDENTIFICADOR;
    }

}
