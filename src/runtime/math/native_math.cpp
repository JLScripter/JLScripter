#include "runtime/math/native_math.hpp"

#include "runtime/core/list.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/value.hpp"
#include "std/console/console.hpp"
#include "runtime/core/function_spec.hpp"
#include "diagnostics/runtime_error.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <random>
#include <sstream>
#include <stdexcept>
#include <vector>
#include <memory>
#include <unordered_map>

namespace {
    Value resultadoNumero(long double value) {
        const double result = static_cast < double >(value);
        if (!std::isfinite(result))
        throw JLRuntimeError(JLErrorCode::ARGUMENT,
            "MathRangeError: resultado fora do intervalo finito de Number.", "core.math");
        return Value::fromNumber(result);
    }
    double numero(const Value & valor) {
        if (valor.tipo != ValueType::NUMBER)
        throw JLRuntimeError(JLErrorCode::TYPE, "matematica nativa espera um numero.", "core.math");
        if (!std::isfinite(valor.numero))
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "matematica nativa exige argumento numerico finito.",
            "core.math");
        return valor.numero;
    }

    int inteiroSeguro(const Value & valor) {
        const double n = numero(valor);
        if (n != std::floor(n) || n < std::numeric_limits < int >::min() || n > std::numeric_limits < int >::max())
        throw JLRuntimeError(JLErrorCode::ARGUMENT,
            "matematica nativa exige inteiro dentro do intervalo suportado.", "core.math");
        return static_cast < int >(n);
    }

    const List & lista(const Value & valor) {
        if (valor.tipo != ValueType::LISTA ||!valor.lista)
        throw JLRuntimeError(JLErrorCode::TYPE, "matematica nativa espera uma lista.", "core.math");
        return * valor.lista;
    }

    std::vector < double > numeros(const Value & valor) {
        std::vector < double > resultado;
        for (const Value & item: lista(valor).valores)
        resultado.push_back(numero(item));
        if (resultado.empty())
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "matematica nativa nao aceita lista vazia.", "core.math");
        return resultado;
    }

    Value criarLista(const std::vector < double > & valores) {
        auto resultado = std::make_shared < List >();
        for (double valor: valores)
        resultado->adicionar(resultadoNumero(valor));
        return Value::fromOwnedLista(std::move(resultado));
    }

    Value criarMatriz(const std::vector < std::vector < double >> & valores);

    std::vector < std::vector < double >> matriz(const Value & valor) {
        std::vector < std::vector < double >> resultado;
        for (const Value & linha: lista(valor).valores)
        resultado.push_back(numeros(linha));
        if (resultado.empty())
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "Matriz vazia.", "core.math");
        const size_t colunas = resultado.front().size();
        if (colunas == 0)
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "Matriz sem colunas.", "core.math");
        for (const auto & linha: resultado)
        if (linha.size() != colunas)
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "Matriz possui linhas com tamanhos diferentes.",
            "core.math");
        return resultado;
    }

    bool eMatriz(const Value & valor) {
        return valor.tipo == ValueType::LISTA && valor.lista &&!valor.lista->valores.empty() &&
        valor.lista->valores.front().tipo == ValueType::LISTA;
    }

    // A representacao normal de List continua sendo "[a, b]", pois ela e
    // utilizada por listas comuns, objetos e JSON. Esta formatacao e exclusiva
    // de matematica nativa: vetores e matrizes ficam legiveis no terminal sem alterar os
    // valores que continuam podendo ser usados em outros calculos.
    std::string formatarLinhaMatematica(const List & valores) {
        std::ostringstream saida;
        for (size_t indice = 0; indice < valores.valores.size(); ++indice) {
            if (indice > 0)
            saida << "  ";
            saida << valores.valores[indice].toString();
        }
        return saida.str();
    }

    std::string formatarMatematico(const Value & valor) {
        if (valor.tipo != ValueType::LISTA ||!valor.lista)
        return valor.toString();

        if (!eMatriz(valor))
        return formatarLinhaMatematica(* valor.lista);

        std::ostringstream saida;
        for (size_t linha = 0; linha < valor.lista->valores.size(); ++linha) {
            const Value & atual = valor.lista->valores[linha];
            if (atual.tipo != ValueType::LISTA ||!atual.lista)
            return valor.toString();
            if (linha > 0)
            saida << '\n';
            saida << formatarLinhaMatematica(* atual.lista);
        }
        return saida.str();
    }

    Value combinarMatrizes(const Value & esquerda, const Value & direita, bool subtracao) {
        const auto a = matriz(esquerda),
        b = matriz(direita);
        if (a.size() != b.size() || a[0].size() != b[0].size())
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "Matrizes incompativeis.", "core.math");
        std::vector < std::vector < double >> resultado = a;
        for (size_t i = 0; i < a.size(); ++i)
        for (size_t j = 0; j < a[0].size(); ++j)
        resultado[i][j] = subtracao?a[i][j] - b[i][j]: a[i][j] + b[i][j];
        return criarMatriz(resultado);
    }

    Value criarMatriz(const std::vector < std::vector < double >> & valores) {
        auto resultado = std::make_shared < List >();
        for (const auto & linha: valores)
        resultado->adicionar(criarLista(linha));
        return Value::fromOwnedLista(std::move(resultado));
    }

    using Matrix = std::vector < std::vector < long double >>;
    Matrix precise(const std::vector < std::vector < double >> & values) {
        Matrix result;
        for (const auto & row: values) result.emplace_back(row.begin(), row.end());
        return result;
    }
    std::size_t pivotRow(const Matrix & values, std::size_t column) {
        auto pivot = column;
        for (std::size_t row = column + 1; row < values.size(); ++row)
        if (std::fabs(values[row][column]) > std::fabs(values[pivot][column])) pivot = row;
        return pivot;
    }
    long double determinante(const std::vector < std::vector < double >> & input) {
        auto values = precise(input);
        long double result = 1;
        for (std::size_t column = 0; column < values.size(); ++column) {
            const auto pivot = pivotRow(values, column);
            if (values[pivot][column] == 0) return 0;
            if (pivot != column) {
                std::swap(values[pivot], values[column]);
                result =- result;
            }
            const auto divisor = values[column][column];
            result *= divisor;
            for (std::size_t row = column + 1; row < values.size(); ++row) {
                const auto factor = values[row][column] / divisor;
                values[row][column] = 0;
                if (factor == 0) continue;
                for (std::size_t j = column + 1; j < values.size(); ++j)
                values[row][j] -= factor * values[column][j];
            }
        }
        return result;
    }

    long double variancia(const std::vector < double > & valores) {
        const long double media = std::accumulate(valores.begin(), valores.end(),
            0.0L) / valores.size();
        long double soma = 0;
        for (long double valor: valores)
        soma +=(valor - media) *(valor - media);
        return soma / valores.size();
    }

    std::mt19937 & gerador() {
        static thread_local std::mt19937 instancia(std::random_device {
        }
        ());
    return instancia;
}

void exigir(const std::vector < Value > & argumentos, size_t quantidade, const char * nome) {
    NativeValidation::count(argumentos.size(), quantidade, quantidade, std::string("math.") + nome);
}
}

void NativeMath::registrar(Module *math) {
    math->definir("PI", resultadoNumero(3.14159265358979323846));
    math->definir("E", resultadoNumero(2.71828182845904523536));

    math->definirNativo("dividir", [](const auto &a) {
        exigir(a, 2, "dividir"); const auto x=numero(a[0]), y=numero(a[1]);
        if (y==0) throw JLRuntimeError(JLErrorCode::ARGUMENT,"MathDivisionError: divisão por zero.","dividir");
        return resultadoNumero(static_cast<long double>(x)/y);
    });
    math->definirNativo("resto", [](const auto &a) {
        exigir(a, 2, "resto"); const auto x=numero(a[0]), y=numero(a[1]);
        if (y==0) throw JLRuntimeError(JLErrorCode::ARGUMENT,"MathDivisionError: resto por zero.","resto");
        return resultadoNumero(std::fmod(x,y));
    });
    math->definirNativo("potencia", [](const auto &a) {
        exigir(a, 2, "potencia"); const auto x=numero(a[0]), y=numero(a[1]);
        if ((x==0 && y<0) || (x<0 && y!=std::trunc(y)))
            throw JLRuntimeError(JLErrorCode::ARGUMENT,"MathDomainError: potência fora do domínio real.","potencia");
        return resultadoNumero(std::pow(static_cast<long double>(x),static_cast<long double>(y)));
    });
    math->definirNativo("subtrair", [](const auto & a) {
        exigir(a, 2, "subtrair");
            if (a[0].tipo == ValueType::NUMBER && a[1].tipo == ValueType::NUMBER)
            return resultadoNumero(numero(a[0]) - numero(a[1]));
            if (a[0].tipo == ValueType::LISTA && a[1].tipo == ValueType::LISTA) {
                if (eMatriz(a[0]) || eMatriz(a[1])) return combinarMatrizes(a[0], a[1], true);
                const auto x = numeros(a[0]),
                y = numeros(a[1]);
                if (x.size() != y.size()) throw JLRuntimeError(JLErrorCode::ARGUMENT,
                    "Vetores incompativeis.", "core.math");
                std::vector < double > r(x.size());
                for (size_t i = 0; i < x.size(); ++i) r[i] = x[i] - y[i];
                return criarLista(r);
            }
            throw JLRuntimeError(JLErrorCode::TYPE,
                "math.subtrair() exige dois numeros, vetores ou matrizes compativeis.", "core.math");
        });
    math->definirNativo("multiplicar", [](const auto & a) {
        exigir(a, 2, "multiplicar");
            if (a[0].tipo == ValueType::NUMBER && a[1].tipo == ValueType::NUMBER)
            return resultadoNumero(static_cast < long double >(numero(a[0])) * numero(a[1]));
            if (a[0].tipo == ValueType::LISTA && a[1].tipo == ValueType::LISTA) {
                const auto esquerda = matriz(a[0]),
                direita = matriz(a[1]);
                if (esquerda[0].size() != direita.size()) throw JLRuntimeError(JLErrorCode::ARGUMENT,
                    
                    "Matrizes incompativeis para multiplicacao.", "core.math");
                std::vector < std::vector < double >> resultado(esquerda.size(),
                    std::vector < double >(direita[0].size()));
                for (size_t i = 0; i < esquerda.size(); ++i) for (size_t j = 0; j < direita[0].size(); ++j) {
                    long double total = 0;
                    for (size_t k = 0; k < direita.size(); ++k) total += static_cast < long double >(esquerda[i][k]) * direita[k][j];
                    resultado[i][j] = resultadoNumero(total).numero;
                }
                return criarMatriz(resultado);
            }
            throw JLRuntimeError(JLErrorCode::ARGUMENT,
                "math.multiplicar() exige dois numeros ou duas matrizes compativeis.", "core.math");
        });
    math->definirNativo("raiz", [](const auto & a) {
        exigir(a, 1,
            "raiz"); const double n = numero(a[0]); if (n < 0) throw JLRuntimeError(JLErrorCode::ARGUMENT,
                
            "Raiz de numero negativo.", "core.math"); return resultadoNumero(std::sqrt(n));
        });
    math->definirNativo("raizCubica", [](const auto & a) {
        exigir(a, 1, "raizCubica"); return resultadoNumero(std::cbrt(numero(a[0])));
        });
    math->definirNativo("absoluto", [](const auto & a) {
        exigir(a, 1, "absoluto"); return resultadoNumero(std::fabs(numero(a[0])));
        });
    math->definirNativo("arredondar", [](const auto & a) {
        exigir(a, 1, "arredondar"); return resultadoNumero(std::round(numero(a[0])));
        });
    math->definirNativo("teto", [](const auto & a) {
        exigir(a, 1, "teto"); return resultadoNumero(std::ceil(numero(a[0])));
        });
    math->definirNativo("piso", [](const auto & a) {
        exigir(a, 1, "piso"); return resultadoNumero(std::floor(numero(a[0])));
        });
    math->definirNativo("truncar", [](const auto & a) {
        exigir(a, 1, "truncar"); return resultadoNumero(std::trunc(numero(a[0])));
        });

    math->definirNativo("seno", [](const auto & a) {
        exigir(a, 1, "seno"); return resultadoNumero(std::sin(numero(a[0])));
        });
    math->definirNativo("cosseno", [](const auto & a) {
        exigir(a, 1, "cosseno"); return resultadoNumero(std::cos(numero(a[0])));
        });
    math->definirNativo("tangente", [](const auto & a) {
        exigir(a, 1, "tangente"); return resultadoNumero(std::tan(numero(a[0])));
        });
    math->definirNativo("aseno", [](const auto & a) {
        exigir(a, 1,
            "aseno"); const auto n = numero(a[0]); if (n <- 1 || n > 1) throw JLRuntimeError(JLErrorCode::ARGUMENT,
                
            "MathDomainError: asin exige valor entre -1 e 1.", "math.aseno"); return resultadoNumero(std::asin(n));
        });
    math->definirNativo("acosseno", [](const auto & a) {
        exigir(a, 1,
            "acosseno"); const auto n = numero(a[0]); if (n <- 1 || n > 1) throw JLRuntimeError(JLErrorCode::ARGUMENT,
                
            "MathDomainError: acos exige valor entre -1 e 1.", "math.acosseno"); return resultadoNumero(std::acos(n));
        });
    math->definirNativo("atangente", [](const auto & a) {
        exigir(a, 1, "atangente"); return resultadoNumero(std::atan(numero(a[0])));
        });
    math->definirNativo("log", [](const auto & a) {
        exigir(a, 1,
            "log"); const auto n = numero(a[0]); if (n <= 0) throw JLRuntimeError(JLErrorCode::ARGUMENT,
                
            "MathDomainError: log exige numero positivo.", "math.log"); return resultadoNumero(std::log(n));
        });
    math->definirNativo("log10", [](const auto & a) {
        exigir(a, 1,
            "log10"); const auto n = numero(a[0]); if (n <= 0) throw JLRuntimeError(JLErrorCode::ARGUMENT,
                
            "MathDomainError: log10 exige numero positivo.", "math.log10"); return resultadoNumero(std::log10(n));
        });
    math->definirNativo("exp", [](const auto & a) {
        exigir(a, 1, "exp"); return resultadoNumero(std::exp(numero(a[0])));
        });

    math->definirNativo("media", [](const auto & a) {
        exigir(a, 1,
            "media"); const auto v = numeros(a[0]); return resultadoNumero(std::accumulate(v.begin(),
                v.end(),
            0.0L) / v.size());
        });
    math->definirNativo("mediana", [](const auto & a) {
        exigir(a, 1, "mediana"); auto v = numeros(a[0]); std::sort(v.begin(),
            v.end()); const size_t m = v.size() / 2; return resultadoNumero(v.size() % 2?v[m]: (static_cast < long double >(v[m - 1]) + v[m]) / 2);
        });
    math->definirNativo("moda", [](const auto & a) {
        exigir(a, 1, "moda"); const auto v = numeros(a[0]); std::unordered_map < double,
        std::size_t > counts; for (auto n: v)++counts[n]; double moda = v[0]; std::size_t maior = 0; for (auto n: v) if (counts[n] > maior) {
            maior = counts[n]; moda = n;
            }
            return resultadoNumero(moda);
        });
    math->definirNativo("maximo", [](const auto & a) {
        exigir(a, 1,
            "maximo"); const auto v = numeros(a[0]); return resultadoNumero(* std::max_element(v.begin(),
                
            v.end()));
        });
    math->definirNativo("minimo", [](const auto & a) {
        exigir(a, 1,
            "minimo"); const auto v = numeros(a[0]); return resultadoNumero(* std::min_element(v.begin(),
                
            v.end()));
        });
    math->definirNativo("variancia", [](const auto & a) {
        exigir(a, 1, "variancia"); return resultadoNumero(variancia(numeros(a[0])));
        });
    math->definirNativo("desvioPadrao", [](const auto & a) {
        exigir(a, 1, "desvioPadrao"); return resultadoNumero(std::sqrt(variancia(numeros(a[0]))));
        });
    math->definirNativo("somaLista", [](const auto & a) {
        exigir(a, 1,
            "somaLista"); const auto v = numeros(a[0]); return resultadoNumero(std::accumulate(v.begin(),
                
            v.end(), 0.0L));
        });
    math->definirNativo("produtoLista", [](const auto & a) {
        exigir(a, 1,
            "produtoLista"); const auto v = numeros(a[0]); return resultadoNumero(std::accumulate(v.begin(),
                
            v.end(), 1.0L, std::multiplies < long double >()));
        });

    math->definirNativo("vetor", [](const auto & a) {
        auto r = std::make_shared < List >(); for (const Value & valor: a) r->adicionar(valor); return Value::fromOwnedLista(std::move(r));
        });
    math->definirNativo("formatar", [](const auto & a) {
        exigir(a, 1, "formatar"); return Value::fromString(formatarMatematico(a[0]));
        });
    math->definirNativo("exibir", [](const auto & a) {
        exigir(a, 1,
            "exibir"); Console::mostrar(formatarMatematico(a[0])); return Value::semRetorno();
        });
    math->definirNativo("normalizar", [](const auto & a) {
        exigir(a, 1,
            "normalizar"); const auto v = numeros(a[0]); double scale = 0; for (auto n: v) scale = std::max(scale,
                
            std::fabs(n)); if (scale == 0) throw JLRuntimeError(JLErrorCode::ARGUMENT,
            "Nao e possivel normalizar vetor nulo.", "core.math"); long double sum = 0; for (auto n: v) {
            const auto x = static_cast < long double >(n) / scale; sum += x * x;
            }
            const auto norm = std::sqrt(sum); std::vector < double > r; for (auto n: v) r.push_back(resultadoNumero((static_cast < long double >(n) / scale) / norm).numero); return criarLista(r);
        });
    math->definirNativo("somar", [](const auto & a) {
        exigir(a, 2,
            "somar"); if (a[0].tipo == ValueType::NUMBER && a[1].tipo == ValueType::NUMBER) return resultadoNumero(static_cast < long double >(numero(a[0])) + numero(a[1])); if (eMatriz(a[0]) || eMatriz(a[1])) return combinarMatrizes(a[0],
                
            a[1], false); const auto x = numeros(a[0]),
        y = numeros(a[1]); if (x.size() != y.size()) throw JLRuntimeError(JLErrorCode::ARGUMENT,
            "Vetores incompativeis.", "core.math"); std::vector < double > r(x.size()); for (size_t i = 0; i < x.size(); ++i) r[i] = x[i] + y[i]; return criarLista(r);
        });
    math->definirNativo("produtoEscalar", [](const auto & a) {
        exigir(a, 2, "produtoEscalar"); const auto x = numeros(a[0]),
        y = numeros(a[1]); if (x.size() != y.size()) throw JLRuntimeError(JLErrorCode::ARGUMENT,
            "Vetores incompativeis.", "core.math"); long double r = 0; for (size_t i = 0; i < x.size(); ++i) r += static_cast < long double >(x[i]) * y[i]; return resultadoNumero(r);
        });
    math->definirNativo("produtoVetorial", [](const auto & a) {
        exigir(a, 2, "produtoVetorial"); const auto x = numeros(a[0]),
        y = numeros(a[1]); if (x.size() != 3 || y.size() != 3) throw JLRuntimeError(JLErrorCode::ARGUMENT,
            
            "Produto vetorial exige vetores 3D.", "core.math"); return criarLista({
            resultadoNumero(static_cast < long double >(x[1]) * y[2] - static_cast < long double >(x[2]) * y[1]).numero,
            resultadoNumero(static_cast < long double >(x[2]) * y[0] - static_cast < long double >(x[0]) * y[2]).numero,
            resultadoNumero(static_cast < long double >(x[0]) * y[1] - static_cast < long double >(x[1]) * y[0]).numero
            });
        });
    math->definirNativo("distancia", [](const auto & a) {
        exigir(a, 2, "distancia"); const auto x = numeros(a[0]),
        y = numeros(a[1]); if (x.size() != y.size()) throw JLRuntimeError(JLErrorCode::ARGUMENT,
            "Vetores incompativeis.", "core.math"); long double r = 0; for (size_t i = 0; i < x.size(); ++i) r = std::hypot(r,
                
            static_cast < long double >(x[i]) - y[i]); return resultadoNumero(r);
        });

    math->definirNativo("matriz", [](const auto & a) {
        exigir(a, 1, "matriz"); matriz(a[0]); return a[0];
        });
    math->definirNativo("transposta", [](const auto & a) {
        exigir(a, 1,
            "transposta"); const auto m = matriz(a[0]); std::vector < std::vector < double >> r(m[0].size(),
                
            std::vector < double >(m.size())); for (size_t i = 0; i < m.size(); ++i) for (size_t j = 0; j < m[0].size(); ++j) r[j][i] = m[i][j]; return criarMatriz(r);
        });
    math->definirNativo("determinante", [](const auto & a) {
        exigir(a, 1,
            "determinante"); const auto m = matriz(a[0]); if (m.size() != m[0].size()) throw JLRuntimeError(JLErrorCode::ARGUMENT,
                
            "Determinante exige matriz quadrada.", "core.math"); return resultadoNumero(determinante(m));
        });
    math->definirNativo("identidade", [](const auto & a) {
        exigir(a, 1,
            "identidade"); const int n = inteiroSeguro(a[0]); if (n <= 0 || n > 1024) throw JLRuntimeError(JLErrorCode::ARGUMENT,
                
            "Identidade exige tamanho de 1 a 1024.", "math.identidade"); std::vector < std::vector < double >> r(n,
                
            std::vector < double >(n)); for (int i = 0; i < n; ++i) r[i][i] = 1; return criarMatriz(r);
        });
    math->definirNativo("inversa", [](const auto & a) {
        exigir(a, 1, "inversa"); const auto m = matriz(a[0]); const auto n = m.size();
            if (n != m[0].size()) throw JLRuntimeError(JLErrorCode::ARGUMENT,
                "Inversa exige matriz quadrada.", "core.math");
            Matrix r(n, std::vector < long double >(2 * n));
            for (std::size_t i = 0; i < n; ++i) {
                for (std::size_t j = 0; j < n; ++j) { r[i][j] = m[i][j]; }
                r[i][n + i] = 1;
            }
            for (std::size_t i = 0; i < n; ++i) {
                const auto p = pivotRow(r, i);
                if (r[p][i] == 0) throw JLRuntimeError(JLErrorCode::ARGUMENT,
                    "Matriz nao possui inversa.", "core.math");
                std::swap(r[i],
                    r[p]); const auto divisor = r[i][i]; for (auto & v: r[i]) v /= divisor;
                for (std::size_t j = 0; j < n; ++j) if (j != i) {
                    const auto factor = r[j][i]; for (std::size_t k = 0; k < 2 * n; ++k) r[j][k] -= factor * r[i][k];
                }
            }
            std::vector < std::vector < double >> result(n, std::vector < double >(n));
            for (std::size_t i = 0; i < n; ++i) for (std::size_t j = 0; j < n; ++j) result[i][j] = resultadoNumero(r[i][n + j]).numero;
            return criarMatriz(result);
        });

    math->definirNativo("aleatorio", [](const auto & a) {
        if (!a.empty()) throw JLRuntimeError(JLErrorCode::ARGUMENT,
            "math.aleatorio() nao recebe argumentos.", "core.math"); return resultadoNumero(std::uniform_real_distribution < double >(0.0,
                
            1.0)(gerador()));
        });
    math->definirNativo("inteiro", [](const auto & a) {
        exigir(a, 2,
            "inteiro"); const int min = inteiroSeguro(a[0]); const int max = inteiroSeguro(a[1]); if (min > max) throw JLRuntimeError(JLErrorCode::ARGUMENT,
                
            "math.inteiro(): minimo deve ser menor ou igual ao maximo.", "core.math"); return resultadoNumero(std::uniform_int_distribution < int >(min,
                
            max)(gerador()));
        });
    math->definirNativo("decimal", [](const auto & a) {
        exigir(a, 2, "decimal"); const auto minimum = numero(a[0]),
        maximum = numero(a[1]); if (minimum > maximum) throw JLRuntimeError(JLErrorCode::ARGUMENT,
            "math.decimal(): minimo deve ser menor ou igual ao maximo.", "math.decimal"); const auto fraction = std::uniform_real_distribution < double >(0,
                
            1)(gerador()); return resultadoNumero((1 - static_cast < long double >(fraction)) * minimum + static_cast < long double >(fraction) * maximum);
        });
    math->definirNativo("booleano", [](const auto & a) {
        if (!a.empty()) throw JLRuntimeError(JLErrorCode::ARGUMENT,
            "math.booleano() nao recebe argumentos.", "core.math"); return Value::fromBoolean(std::bernoulli_distribution(0.5)(gerador()));
        });
    math->definirNativo("radianos", [](const auto & a) {
        exigir(a, 1,
            "radianos"); return resultadoNumero(numero(a[0]) *(3.14159265358979323846L / 180.0L));
        });
    math->definirNativo("graus", [](const auto & a) {
        exigir(a, 1,
            "graus"); return resultadoNumero(numero(a[0]) *(180.0L / 3.14159265358979323846L));
        });
    for (const auto & [alias, original]: std::vector < std::pair < std::string, std::string >> {
        {
            "subtract",
            "subtrair"
            },
            {
                "multiply",
                "multiplicar"
            },
            {
                "sqrt",
                "raiz"
            },
            {
                "cbrt",
                "raizCubica"
            },
            {
                "abs",
                "absoluto"
            },
            {
                "round",
                "arredondar"
            },
            {
                "ceil",
                "teto"
            },
            {
                "floor",
                "piso"
            },
            {
                "trunc",
                "truncar"
            },
            {
                "sin",
                "seno"
            },
            {
                "cos",
                "cosseno"
            },
            {
                "tan",
                "tangente"
            },
            {
                "asin",
                "aseno"
            },
            {
                "acos",
                "acosseno"
            },
            {
                "atan",
                "atangente"
            },
            {
                "mean",
                "media"
            },
            {
                "median",
                "mediana"
            },
            {
                "mode",
                "moda"
            },
            {
                "max",
                "maximo"
            },
            {
                "min",
                "minimo"
            },
            {
                "variance",
                "variancia"
            },
            {
                "standardDeviation",
                "desvioPadrao"
            },
            {
                "sum",
                "somaLista"
            },
            {
                "product",
                "produtoLista"
            },
            {
                "vector",
                "vetor"
            },
            {
                "format",
                "formatar"
            },
            {
                "display",
                "exibir"
            },
            {
                "normalize",
                "normalizar"
            },
            {
                "add",
                "somar"
            },
            {
                "dot",
                "produtoEscalar"
            },
            {
                "cross",
                "produtoVetorial"
            },
            {
                "distance",
                "distancia"
            },
            {
                "matrix",
                "matriz"
            },
            {
                "transpose",
                "transposta"
            },
            {
                "determinant",
                "determinante"
            },
            {
                "identity",
                "identidade"
            },
            {
                "inverse",
                "inversa"
            },
            {
                "random",
                "aleatorio"
            },
            {
                "integer",
                "inteiro"
            },
            {
                "boolean",
                "booleano"
            },
            {
                "radians",
                "radianos"
            },
            {
                "degrees",
                "graus"
            }
        })
    if (alias != original)
    math->definirAliasNativo(alias, original);
    math->definirAliasNativo("divide", "dividir");
    math->definirAliasNativo("remainder", "resto");
    math->definirAliasNativo("pow", "potencia");
    math->definirAliasNativo("inteiroAleatorio", "inteiro");
    math->definirAliasNativo("randomInteger", "inteiro");
    math->definirAliasNativo("decimalAleatorio", "decimal");
    math->definirAliasNativo("randomDecimal", "decimal");

}

Module &NativeMath::modulo() {
    static const auto module = [] {
        auto value = std::make_unique<Module>("core.math");
        registrar(value.get());
        return value;
    }();
    return *module;
}
std::vector<std::string> NativeMath::nomes() {
    auto result = modulo().nomesPublicos();
    result.erase(std::remove_if(result.begin(), result.end(), [](const auto &name) { return !modulo().existeNativo(name); }),result.end());
    return result;
}
bool NativeMath::existe(const std::string &name) { return modulo().existeNativo(name); }
