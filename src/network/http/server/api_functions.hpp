#pragma once
#include "runtime/core/value.hpp"

// Funcionalidade compartilhada da camada HTTP nativa da linguagem:
// - consultarUrlValor / requisicaoValor: cliente HTTP (GET e demais metodos)
// - criarApiValor: servidor HTTP embutido
// Usada pela funcao nativa global api()/criarApi() (builtin) e pelo
// modulo oficial #api, garantindo um unico comportamento para ambos.

// Cria o objeto nativo HttpServer e o envolve em um Value.
Value criarApiValor(int porta);
Value criarApiValor(int porta, const std::string &host);

// Executa GET e devolve um objeto de resultado com o formato:
// { sucesso, status, corpo, conteudo, cabecalhos, tempoMs, bytes, erro }
Value consultarUrlValor(const std::string &url);

// Executa um metodo HTTP arbitrario (GET/POST/PUT/PATCH/DELETE/HEAD).
// corpo: STRING (texto bruto) ou OBJECT (vira JSON); null = sem corpo.
// cabecalhos: OBJECT com pares nome->valor; null = sem cabecalhos extras.
Value requisicaoValor(const std::string &metodo,
                      const std::string &url,
                      const Value &corpo = Value(),
                      const Value &cabecalhos = Value());
