#pragma once

#include "runtime/core/value.hpp"

#include <string>
#include <unordered_map>
#include <vector>

class Object
{
private:
    std::unordered_map<
        std::string,
        Value>
        propriedades;
    std::vector<std::string> ordemPropriedades;
    std::string representacaoTexto;
    bool possuiRepresentacaoTexto = false;

public:
    Object();

    void definir(
        const std::string &nome,
        const Value &valor);

    void atribuir(
        const std::string &nome,
        const Value &valor);

    Value obter(
        const std::string &nome);

    void remover(
        const std::string &nome);

    void limpar();

    int tamanho() const;

    const std::unordered_map<std::string, Value>& itens() const;
    const std::vector<std::string>& ordem() const;

    void definirRepresentacao(const std::string& texto);
    bool possuiRepresentacao() const;
    const std::string& representacao() const;

    bool existe(
        const std::string &nome);
};
