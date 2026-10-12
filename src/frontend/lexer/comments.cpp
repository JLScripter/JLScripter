#include "frontend/lexer/comments.hpp"

Comments::Comments(Scanner& scanner)
    : scanner(scanner)
{

}

// ==========================================
// Ignorar comentários
// ==========================================

bool Comments::ignorar()
{

    // Não é comentário
    if(scanner.atual() != '/')
        return false;

    // ============================
    // Comentário de linha
    // //
    // ============================

    if(scanner.proximo() == '/')
    {

        scanner.avancar();
        scanner.avancar();

        while(!scanner.terminou())
        {

            if(scanner.atual() == '\n')
                break;

            scanner.avancar();

        }

        return true;

    }

    // ============================
    // Comentário de bloco
    // /* */
    // ============================

    if(scanner.proximo() == '*')
    {

        scanner.avancar();
        scanner.avancar();

        while(!scanner.terminou())
        {

            if(scanner.atual() == '*' &&
               scanner.proximo() == '/')
            {

                scanner.avancar();
                scanner.avancar();

                break;

            }

            scanner.avancar();

        }

        return true;

    }

    return false;

}