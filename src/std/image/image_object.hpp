#pragma once

#include "runtime/core/native_object.hpp"
#include "runtime/core/value.hpp"

#include <string>
#include <vector>

class ImageObject final : public NativeObject
{
public:
    explicit ImageObject(const std::string &caminho);
    explicit ImageObject(const std::vector<std::uint8_t>& encoded);
    bool possuiPropriedade(const std::string &nome) const override;
    Value obterPropriedade(const std::string &nome) const override;
    bool possuiMetodo(const std::string &nome) const override;
    Value executarMetodo(const std::string &nome, const std::vector<Value> &argumentos) override;

private:
    int larguraImagem = 0;
    int alturaImagem = 0;
    std::string formatoImagem;
    std::vector<unsigned char> pixels;

    void redimensionar(int largura, int altura);
    void cortar(int x, int y, int largura, int altura);
    void girar(int graus);
    void espelhar();
    void salvar(const std::string &caminho) const;
    Value pngBytes() const;
};
