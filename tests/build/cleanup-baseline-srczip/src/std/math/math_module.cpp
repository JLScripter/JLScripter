#include "math_module.hpp"

#include "../../runtime/list.hpp"
#include "../../runtime/module.hpp"
#include "../../runtime/value.hpp"
#include "../console.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <random>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace
{
    double numero(const Value &valor)
    {
        if (valor.tipo != ValueType::NUMBER)
            throw std::runtime_error("#math espera um numero.");
        return valor.numero;
    }

    const List &lista(const Value &valor)
    {
        if (valor.tipo != ValueType::LISTA || !valor.lista)
            throw std::runtime_error("#math espera uma lista.");
        return *valor.lista;
    }

    std::vector<double> numeros(const Value &valor)
    {
        std::vector<double> resultado;
        for (const Value &item : lista(valor).valores)
            resultado.push_back(numero(item));
        if (resultado.empty())
            throw std::runtime_error("#math nao aceita lista vazia.");
        return resultado;
    }

    Value criarLista(const std::vector<double> &valores)
    {
        auto *resultado = new List();
        for (double valor : valores)
            resultado->adicionar(Value::fromNumber(valor));
        return Value::fromLista(resultado);
    }

    Value criarMatriz(const std::vector<std::vector<double>> &valores);

    std::vector<std::vector<double>> matriz(const Value &valor)
    {
        std::vector<std::vector<double>> resultado;
        for (const Value &linha : lista(valor).valores)
            resultado.push_back(numeros(linha));
        if (resultado.empty())
            throw std::runtime_error("Matriz vazia.");
        const size_t colunas = resultado.front().size();
        if (colunas == 0)
            throw std::runtime_error("Matriz sem colunas.");
        for (const auto &linha : resultado)
            if (linha.size() != colunas)
                throw std::runtime_error("Matriz possui linhas com tamanhos diferentes.");
        return resultado;
    }

    bool eMatriz(const Value &valor)
    {
        return valor.tipo == ValueType::LISTA && valor.lista && !valor.lista->valores.empty() &&
               valor.lista->valores.front().tipo == ValueType::LISTA;
    }

    // A representacao normal de List continua sendo "[a, b]", pois ela e
    // utilizada por listas comuns, objetos e JSON. Esta formatacao e exclusiva
    // de #math: vetores e matrizes ficam legiveis no terminal sem alterar os
    // valores que continuam podendo ser usados em outros calculos.
    std::string formatarLinhaMatematica(const List &valores)
    {
        std::ostringstream saida;
        for (size_t indice = 0; indice < valores.valores.size(); ++indice)
        {
            if (indice > 0)
                saida << "  ";
            saida << valores.valores[indice].toString();
        }
        return saida.str();
    }

    std::string formatarMatematico(const Value &valor)
    {
        if (valor.tipo != ValueType::LISTA || !valor.lista)
            return valor.toString();

        if (!eMatriz(valor))
            return formatarLinhaMatematica(*valor.lista);

        std::ostringstream saida;
        for (size_t linha = 0; linha < valor.lista->valores.size(); ++linha)
        {
            const Value &atual = valor.lista->valores[linha];
            if (atual.tipo != ValueType::LISTA || !atual.lista)
                return valor.toString();
            if (linha > 0)
                saida << '\n';
            saida << formatarLinhaMatematica(*atual.lista);
        }
        return saida.str();
    }

    Value combinarMatrizes(const Value &esquerda, const Value &direita, bool subtracao)
    {
        const auto a = matriz(esquerda), b = matriz(direita);
        if (a.size() != b.size() || a[0].size() != b[0].size())
            throw std::runtime_error("Matrizes incompativeis.");
        std::vector<std::vector<double>> resultado = a;
        for (size_t i = 0; i < a.size(); ++i)
            for (size_t j = 0; j < a[0].size(); ++j)
                resultado[i][j] = subtracao ? a[i][j] - b[i][j] : a[i][j] + b[i][j];
        return criarMatriz(resultado);
    }

    Value criarMatriz(const std::vector<std::vector<double>> &valores)
    {
        auto *resultado = new List();
        for (const auto &linha : valores)
            resultado->adicionar(criarLista(linha));
        return Value::fromLista(resultado);
    }

    double determinante(std::vector<std::vector<double>> valores)
    {
        const size_t tamanho = valores.size();
        if (tamanho == 1)
            return valores[0][0];
        if (tamanho == 2)
            return valores[0][0] * valores[1][1] - valores[0][1] * valores[1][0];
        double resultado = 0.0;
        for (size_t coluna = 0; coluna < tamanho; ++coluna)
        {
            std::vector<std::vector<double>> menor;
            for (size_t linha = 1; linha < tamanho; ++linha)
            {
                std::vector<double> novaLinha;
                for (size_t indice = 0; indice < tamanho; ++indice)
                    if (indice != coluna)
                        novaLinha.push_back(valores[linha][indice]);
                menor.push_back(novaLinha);
            }
            resultado += (coluna % 2 == 0 ? 1.0 : -1.0) * valores[0][coluna] * determinante(menor);
        }
        return resultado;
    }

    double variancia(const std::vector<double> &valores)
    {
        const double media = std::accumulate(valores.begin(), valores.end(), 0.0) / valores.size();
        double soma = 0.0;
        for (double valor : valores)
            soma += (valor - media) * (valor - media);
        return soma / valores.size();
    }

    std::mt19937 &gerador()
    {
        static std::mt19937 instancia(std::random_device{}());
        return instancia;
    }

    void exigir(const std::vector<Value> &argumentos, size_t quantidade, const char *nome)
    {
        if (argumentos.size() != quantidade)
            throw std::runtime_error(std::string("math.") + nome + "() recebeu quantidade invalida de argumentos.");
    }
}

Module *MathModule::criar()
{
    auto *math = new Module("math");
    math->definir("PI", Value::fromNumber(3.14159265358979323846));
    math->definir("E", Value::fromNumber(2.71828182845904523536));

    math->definirNativo("soma", [](const auto &a)
                        { exigir(a, 2, "soma"); return Value::fromNumber(numero(a[0]) + numero(a[1])); });
    math->definirNativo("subtrair", [](const auto &a)
                        {
        exigir(a, 2, "subtrair");
        if (a[0].tipo == ValueType::LISTA && a[1].tipo == ValueType::LISTA) {
            if (eMatriz(a[0]) || eMatriz(a[1])) return combinarMatrizes(a[0], a[1], true);
            const auto x = numeros(a[0]), y = numeros(a[1]);
            if (x.size() != y.size()) throw std::runtime_error("Vetores incompativeis.");
            std::vector<double> r(x.size());
            for (size_t i = 0; i < x.size(); ++i) r[i] = x[i] - y[i];
            return criarLista(r);
        }
        return Value::fromNumber(numero(a[0]) - numero(a[1])); });
    math->definirNativo("multiplicar", [](const auto &a)
                        {
        exigir(a, 2, "multiplicar");
        if (a[0].tipo == ValueType::LISTA && a[1].tipo == ValueType::LISTA) {
            const auto esquerda = matriz(a[0]), direita = matriz(a[1]);
            if (esquerda[0].size() != direita.size()) throw std::runtime_error("Matrizes incompativeis para multiplicacao.");
            std::vector<std::vector<double>> resultado(esquerda.size(), std::vector<double>(direita[0].size()));
            for (size_t i = 0; i < esquerda.size(); ++i) for (size_t j = 0; j < direita[0].size(); ++j)
                for (size_t k = 0; k < direita.size(); ++k) resultado[i][j] += esquerda[i][k] * direita[k][j];
            return criarMatriz(resultado);
        }
        return Value::fromNumber(numero(a[0]) * numero(a[1])); });
    math->definirNativo("dividir", [](const auto &a)
                        { exigir(a, 2, "dividir"); const double b = numero(a[1]); if (b == 0) throw std::runtime_error("Divisao por zero."); return Value::fromNumber(numero(a[0]) / b); });
    math->definirNativo("resto", [](const auto &a)
                        { exigir(a, 2, "resto"); const double b = numero(a[1]); if (b == 0) throw std::runtime_error("Divisao por zero."); return Value::fromNumber(std::fmod(numero(a[0]), b)); });
    math->definirNativo("potencia", [](const auto &a)
                        { exigir(a, 2, "potencia"); return Value::fromNumber(std::pow(numero(a[0]), numero(a[1]))); });
    math->definirNativo("raiz", [](const auto &a)
                        { exigir(a, 1, "raiz"); const double n = numero(a[0]); if (n < 0) throw std::runtime_error("Raiz de numero negativo."); return Value::fromNumber(std::sqrt(n)); });
    math->definirNativo("raizCubica", [](const auto &a)
                        { exigir(a, 1, "raizCubica"); return Value::fromNumber(std::cbrt(numero(a[0]))); });
    math->definirNativo("absoluto", [](const auto &a)
                        { exigir(a, 1, "absoluto"); return Value::fromNumber(std::fabs(numero(a[0]))); });
    math->definirNativo("arredondar", [](const auto &a)
                        { exigir(a, 1, "arredondar"); return Value::fromNumber(std::round(numero(a[0]))); });
    math->definirNativo("teto", [](const auto &a)
                        { exigir(a, 1, "teto"); return Value::fromNumber(std::ceil(numero(a[0]))); });
    math->definirNativo("piso", [](const auto &a)
                        { exigir(a, 1, "piso"); return Value::fromNumber(std::floor(numero(a[0]))); });
    math->definirNativo("truncar", [](const auto &a)
                        { exigir(a, 1, "truncar"); return Value::fromNumber(std::trunc(numero(a[0]))); });

    math->definirNativo("seno", [](const auto &a)
                        { exigir(a, 1, "seno"); return Value::fromNumber(std::sin(numero(a[0]))); });
    math->definirNativo("cosseno", [](const auto &a)
                        { exigir(a, 1, "cosseno"); return Value::fromNumber(std::cos(numero(a[0]))); });
    math->definirNativo("tangente", [](const auto &a)
                        { exigir(a, 1, "tangente"); return Value::fromNumber(std::tan(numero(a[0]))); });
    math->definirNativo("aseno", [](const auto &a)
                        { exigir(a, 1, "aseno"); return Value::fromNumber(std::asin(numero(a[0]))); });
    math->definirNativo("acosseno", [](const auto &a)
                        { exigir(a, 1, "acosseno"); return Value::fromNumber(std::acos(numero(a[0]))); });
    math->definirNativo("atangente", [](const auto &a)
                        { exigir(a, 1, "atangente"); return Value::fromNumber(std::atan(numero(a[0]))); });
    math->definirNativo("log", [](const auto &a)
                        { exigir(a, 1, "log"); return Value::fromNumber(std::log(numero(a[0]))); });
    math->definirNativo("log10", [](const auto &a)
                        { exigir(a, 1, "log10"); return Value::fromNumber(std::log10(numero(a[0]))); });
    math->definirNativo("exp", [](const auto &a)
                        { exigir(a, 1, "exp"); return Value::fromNumber(std::exp(numero(a[0]))); });

    math->definirNativo("media", [](const auto &a)
                        { exigir(a, 1, "media"); const auto v = numeros(a[0]); return Value::fromNumber(std::accumulate(v.begin(), v.end(), 0.0) / v.size()); });
    math->definirNativo("mediana", [](const auto &a)
                        { exigir(a, 1, "mediana"); auto v = numeros(a[0]); std::sort(v.begin(), v.end()); const size_t m = v.size() / 2; return Value::fromNumber(v.size() % 2 ? v[m] : (v[m - 1] + v[m]) / 2); });
    math->definirNativo("moda", [](const auto &a)
                        { exigir(a, 1, "moda"); const auto v = numeros(a[0]); double moda = v[0]; size_t maior = 0; for (double candidato : v) { const size_t vezes = std::count(v.begin(), v.end(), candidato); if (vezes > maior) { maior = vezes; moda = candidato; } } return Value::fromNumber(moda); });
    math->definirNativo("maximo", [](const auto &a)
                        { exigir(a, 1, "maximo"); const auto v = numeros(a[0]); return Value::fromNumber(*std::max_element(v.begin(), v.end())); });
    math->definirNativo("minimo", [](const auto &a)
                        { exigir(a, 1, "minimo"); const auto v = numeros(a[0]); return Value::fromNumber(*std::min_element(v.begin(), v.end())); });
    math->definirNativo("variancia", [](const auto &a)
                        { exigir(a, 1, "variancia"); return Value::fromNumber(variancia(numeros(a[0]))); });
    math->definirNativo("desvioPadrao", [](const auto &a)
                        { exigir(a, 1, "desvioPadrao"); return Value::fromNumber(std::sqrt(variancia(numeros(a[0])))); });
    math->definirNativo("somaLista", [](const auto &a)
                        { exigir(a, 1, "somaLista"); const auto v = numeros(a[0]); return Value::fromNumber(std::accumulate(v.begin(), v.end(), 0.0)); });
    math->definirNativo("produtoLista", [](const auto &a)
                        { exigir(a, 1, "produtoLista"); const auto v = numeros(a[0]); return Value::fromNumber(std::accumulate(v.begin(), v.end(), 1.0, std::multiplies<double>())); });

    math->definirNativo("vetor", [](const auto &a)
                        { auto* r = new List(); for (const Value& valor : a) r->adicionar(valor); return Value::fromLista(r); });
    math->definirNativo("formatar", [](const auto &a)
                        { exigir(a, 1, "formatar"); return Value::fromString(formatarMatematico(a[0])); });
    math->definirNativo("exibir", [](const auto &a)
                        { exigir(a, 1, "exibir"); Console::mostrar(formatarMatematico(a[0])); return Value::semRetorno(); });
    math->definirNativo("tamanho", [](const auto &a)
                        { exigir(a, 1, "tamanho"); return Value::fromNumber(lista(a[0]).valores.size()); });
    math->definirNativo("normalizar", [](const auto &a)
                        { exigir(a, 1, "normalizar"); const auto v = numeros(a[0]); double norma = 0; for (double n : v) norma += n * n; norma = std::sqrt(norma); if (norma == 0) throw std::runtime_error("Nao e possivel normalizar vetor nulo."); std::vector<double> r; for (double n : v) r.push_back(n / norma); return criarLista(r); });
    math->definirNativo("somar", [](const auto &a)
                        { exigir(a, 2, "somar"); if (eMatriz(a[0]) || eMatriz(a[1])) return combinarMatrizes(a[0], a[1], false); const auto x = numeros(a[0]), y = numeros(a[1]); if (x.size() != y.size()) throw std::runtime_error("Vetores incompativeis."); std::vector<double> r(x.size()); for (size_t i=0;i<x.size();++i) r[i]=x[i]+y[i]; return criarLista(r); });
    math->definirNativo("produtoEscalar", [](const auto &a)
                        { exigir(a, 2, "produtoEscalar"); const auto x=numeros(a[0]), y=numeros(a[1]); if(x.size()!=y.size()) throw std::runtime_error("Vetores incompativeis."); double r=0; for(size_t i=0;i<x.size();++i) r+=x[i]*y[i]; return Value::fromNumber(r); });
    math->definirNativo("produtoVetorial", [](const auto &a)
                        { exigir(a,2,"produtoVetorial"); const auto x=numeros(a[0]), y=numeros(a[1]); if(x.size()!=3||y.size()!=3) throw std::runtime_error("Produto vetorial exige vetores 3D."); return criarLista({x[1]*y[2]-x[2]*y[1],x[2]*y[0]-x[0]*y[2],x[0]*y[1]-x[1]*y[0]}); });
    math->definirNativo("distancia", [](const auto &a)
                        { exigir(a,2,"distancia"); const auto x=numeros(a[0]), y=numeros(a[1]); if(x.size()!=y.size()) throw std::runtime_error("Vetores incompativeis."); double r=0; for(size_t i=0;i<x.size();++i) r+=(x[i]-y[i])*(x[i]-y[i]); return Value::fromNumber(std::sqrt(r)); });

    math->definirNativo("matriz", [](const auto &a)
                        { exigir(a, 1, "matriz"); matriz(a[0]); return a[0]; });
    math->definirNativo("transposta", [](const auto &a)
                        { exigir(a,1,"transposta"); const auto m=matriz(a[0]); std::vector<std::vector<double>> r(m[0].size(),std::vector<double>(m.size())); for(size_t i=0;i<m.size();++i) for(size_t j=0;j<m[0].size();++j) r[j][i]=m[i][j]; return criarMatriz(r); });
    math->definirNativo("determinante", [](const auto &a)
                        { exigir(a,1,"determinante"); const auto m=matriz(a[0]); if(m.size()!=m[0].size()) throw std::runtime_error("Determinante exige matriz quadrada."); return Value::fromNumber(determinante(m)); });
    math->definirNativo("identidade", [](const auto &a)
                        { exigir(a,1,"identidade"); const int n=static_cast<int>(numero(a[0])); if(n<=0) throw std::runtime_error("Tamanho da identidade invalido."); std::vector<std::vector<double>> r(n,std::vector<double>(n)); for(int i=0;i<n;++i) r[i][i]=1; return criarMatriz(r); });
    math->definirNativo("inversa", [](const auto &a)
                        { exigir(a,1,"inversa"); auto m=matriz(a[0]); const size_t n=m.size(); if(n!=m[0].size()) throw std::runtime_error("Inversa exige matriz quadrada."); std::vector<std::vector<double>> r(n,std::vector<double>(2*n)); for(size_t i=0;i<n;++i){ for(size_t j=0;j<n;++j)r[i][j]=m[i][j]; r[i][n+i]=1; } for(size_t i=0;i<n;++i){ size_t p=i; for(size_t j=i+1;j<n;++j)if(std::fabs(r[j][i])>std::fabs(r[p][i]))p=j; if(std::fabs(r[p][i])<1e-12)throw std::runtime_error("Matriz nao possui inversa."); std::swap(r[i],r[p]); const double d=r[i][i]; for(double& v:r[i])v/=d; for(size_t j=0;j<n;++j)if(j!=i){const double f=r[j][i];for(size_t k=0;k<2*n;++k)r[j][k]-=f*r[i][k];}} std::vector<std::vector<double>> inv(n,std::vector<double>(n));for(size_t i=0;i<n;++i)for(size_t j=0;j<n;++j)inv[i][j]=r[i][n+j];return criarMatriz(inv); });

    math->definirNativo("aleatorio", [](const auto &a)
                        { if(!a.empty()) throw std::runtime_error("math.aleatorio() nao recebe argumentos."); return Value::fromNumber(std::uniform_real_distribution<double>(0.0,1.0)(gerador())); });
    math->definirNativo("inteiro", [](const auto &a)
                        { exigir(a,2,"inteiro"); const int min = static_cast<int>(numero(a[0])); const int max = static_cast<int>(numero(a[1])); if (min > max) throw std::runtime_error("math.inteiro(): minimo deve ser menor ou igual ao maximo."); return Value::fromNumber(std::uniform_int_distribution<int>(min, max)(gerador())); });
    math->definirNativo("decimal", [](const auto &a)
                        { exigir(a,2,"decimal"); return Value::fromNumber(std::uniform_real_distribution<double>(numero(a[0]),numero(a[1]))(gerador())); });
    math->definirNativo("booleano", [](const auto &a)
                        { if(!a.empty()) throw std::runtime_error("math.booleano() nao recebe argumentos."); return Value::fromBoolean(std::bernoulli_distribution(0.5)(gerador())); });
    math->definirNativo("radianos", [](const auto &a)
                        { exigir(a,1,"radianos"); return Value::fromNumber(numero(a[0])*3.14159265358979323846/180.0); });
    math->definirNativo("graus", [](const auto &a)
                        { exigir(a,1,"graus"); return Value::fromNumber(numero(a[0])*180.0/3.14159265358979323846); });
    math->definirNativo("maior", [](const auto &a)
                        { exigir(a,2,"maior"); return Value::fromBoolean(numero(a[0])>numero(a[1])); });
    math->definirNativo("menor", [](const auto &a)
                        { exigir(a,2,"menor"); return Value::fromBoolean(numero(a[0])<numero(a[1])); });
    math->definirNativo("igual", [](const auto &a)
                        { exigir(a,2,"igual"); return Value::fromBoolean(numero(a[0])==numero(a[1])); });
    math->definirNativo("entre", [](const auto &a)
                        { exigir(a,3,"entre"); const double n=numero(a[0]); return Value::fromBoolean(n>=numero(a[1])&&n<=numero(a[2])); });
    return math;
}
