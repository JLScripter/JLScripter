#include "frontend/lexer/lexer.hpp"
#include "frontend/parser/parser.hpp"

#include <iostream>
#include <stdexcept>

namespace
{
      void check(bool condition, const char *message)
      {
            if (!condition)
                  throw std::runtime_error(message);
      }
}

int main()
{
      try
      {
            for (const std::string keyword : {"va", "let", "ins"})
            {
                  Lexer lexer(keyword + " value = 42");
                  Parser parser(lexer.analisar());
                  const auto tree = parser.analisar();
                  check(tree.size() == 1 && tree[0]->tipo == NodeType::VARIABLE,
                        "Variable aliases must share VariableNode");
                  const auto *variable = static_cast<VariableNode *>(tree[0]);
                  check(variable->nome == "value" && variable->valor->tipo == NodeType::NUMBER,
                        "Variable alias lost initializer or binding");
            }
            Lexer aliases("return retorne as como returnValue aside");
            const auto tokens = aliases.analisar();
            check(tokens.size() == 7, "Contagem de tokens incorreta");
            check(tokens[0].tipo == TokenType::RETORNE && tokens[1].tipo == TokenType::RETORNE,
                  "return e retorne devem compartilhar o mesmo token");
            check(tokens[2].tipo == TokenType::AS && tokens[3].tipo == TokenType::AS,
                  "as e como devem compartilhar o mesmo token");
            check(tokens[4].tipo == TokenType::IDENTIFICADOR && tokens[5].tipo == TokenType::IDENTIFICADOR,
                  "Aliases nao devem capturar prefixos de identificadores");

            for (const std::string source : {
                     "func answer() { return 42 }", "answer() { retorne 42 }"})
            {
                  Lexer lexer(source);
                  Parser parser(lexer.analisar());
                  const auto tree = parser.analisar();
                  check(tree.size() == 1 && tree[0]->tipo == NodeType::FUNCTION, "FunctionNode ausente");
                  const auto *function = static_cast<FunctionNode *>(tree[0]);
                  const auto *body = static_cast<BlockNode *>(function->corpo);
                  check(body->comandos.size() == 1 && body->comandos[0]->tipo == NodeType::RETURN,
                        "Aliases devem gerar o mesmo ReturnNode");
                  check(static_cast<ReturnNode *>(body->comandos[0])->valor->tipo == NodeType::NUMBER,
                        "Valor do retorno foi perdido");
            }

            Lexer imports("import #file as files; import [#csv como tabela, #json as data]");
            Parser parser(imports.analisar());
            const auto tree = parser.analisar();
            check(tree.size() == 2 && tree[0]->tipo == NodeType::IMPORT && tree[1]->tipo == NodeType::IMPORT_LIST,
                  "Imports com aliases PT/EN devem preservar a AST");
            check(static_cast<ImportNode *>(tree[0])->apelido == "files", "Alias ingles simples perdido");
            const auto *list = static_cast<ImportListNode *>(tree[1]);
            check(list->imports.size() == 2 && list->imports[0]->apelido == "tabela" && list->imports[1]->apelido == "data",
                  "Aliases mistos PT/EN perdidos");

            Lexer keywordArgument("enviar(para: 42)");
            Parser callParser(keywordArgument.analisar());
            const auto callTree = callParser.analisar();
            const auto *call = static_cast<CallNode *>(callTree[0]);
            check(callTree[0]->tipo == NodeType::CALL && call->argumentosNomeados.size() == 1,
                  "Keyword deve ser aceita somente como rotulo de argumento nomeado");
            check(call->argumentosNomeados[0]->nome == "para", "Rotulo nativo reservado perdido");

            std::cout << "RETURN_ALIAS_PARSER_UNIT_OK\n";
            return 0;
      }
      catch (const std::exception &error)
      {
            std::cerr << error.what() << '\n';
            return 1;
      }
}
