#include "frontend/lexer/lexer.hpp"
#include "frontend/parser/parser.hpp"
#include <iostream>
#include <stdexcept>

int main()
{
    try
    {
        for (const std::string source : {
                 "try {} catch (error) {} finally {}", "tente {} capture (erro) {} finalmente {}",
                 "try {} finally {}", "tente {} capture (erro) {}"})
        {
            Lexer lexer(source);
            Parser parser(lexer.analisar());
            const auto tree = parser.analisar();
            if (tree.size() != 1 || tree[0]->tipo != NodeType::TRY)
                throw std::runtime_error("AST de excecao incorreta");
            const auto *node = static_cast<TryNode *>(tree[0]);
            if (!node->body || (!node->handler && !node->finalizer))
                throw std::runtime_error("TryNode incompleto");
        }
        for (const std::string source : {"try {}", "try {} capture (e) {}",
                                         "tente {} finally {}", "try {} catch (42) {}"})
        {
            bool rejected = false;
            try
            {
                Lexer lexer(source);
                Parser parser(lexer.analisar());
                parser.analisar();
            }
            catch (const std::exception &)
            {
                rejected = true;
            }
            if (!rejected)
                throw std::runtime_error("Sintaxe de excecao invalida foi aceita");
        }
        std::cout << "EXCEPTION_PARSER_UNIT_OK\n";
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
