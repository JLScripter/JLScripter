#ifndef CONSOLE_HPP
#define CONSOLE_HPP


#include <string>


class Console
{


public:


    // imprime normal
    static void mostrar(
        std::string texto
    );


    // erro
    static void erro(
        std::string texto
    );


    // aviso
    static void aviso(
        std::string texto
    );


    // informação
    static void info(
        std::string texto
    );

    static void sucesso(
        std::string texto
    );

    static void definirTitulo(
        const std::string& texto
    );

    static void esperarMs(int milissegundos);


    // entrada do usuário
    static std::string entrada();
    static std::string entrada(const std::string& prompt, bool password = false);



    // limpar terminal
    static void limpar();



    // pausa
    static void esperar();



};


#endif
