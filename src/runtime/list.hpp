#pragma once

#include <vector>
#include <algorithm>

class Value;

class List
{
public:

    std::vector<Value> valores;

    List();

    // adicionar no final
    void adicionar(
        const Value& valor);

    // remover último elemento
    void remover();

    // inserir em posição
    void inserir(
        int indice,
        const Value& valor);

    // remover por posição
    void removerEm(
        int indice);

    // quantidade
    int tamanho();

    // apagar tudo
    void limpar();

    // verifica se existe
    bool contem(
        const Value& valor);

    // retorna índice
    int indiceDe(
        const Value& valor);

    // inverter ordem
    void inverter();

    // ordenar números
    void ordenar();
};