#pragma once

#include "runtime/core/value.hpp"
#include "runtime/core/call_arguments.hpp"

#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

class Builtin
{
public:

    using Funcao = std::function<
        Value(const std::vector<Value>&)
    >;

    // Inicializa todas as funções nativas
    static void iniciar();

    // Verifica se existe uma função nativa
    static bool existe(
        const std::string& nome
    );

    // Executa uma função nativa
    static Value executar(
        const std::string& nome,
        const std::vector<Value>& argumentos
    );
    static Value executar(const std::string& nome, const CallArguments& argumentos);

private:

    static std::unordered_map<
        std::string,
        Funcao
    > funcoes;

    // Registro das bibliotecas nativas
    static void registrarConsole();
    static void registrarConversoes();
    static void registrarUtilidades();
    static void registrarAleatorio();
    static void registrarApi();

    // Utilitário interno
    static void verificarArgumentos(
        const std::vector<Value>& argumentos,
        size_t minimo
    );
};
