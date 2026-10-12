#include "application/cli/source_completeness.hpp"

#include "frontend/lexer/lexer.hpp"
#include "frontend/parser/parser.hpp"

#include <exception>

SourceState SourceCompleteness::classify(const std::string& source)
{
    try
    {
        Lexer lexer(source);
        Parser parser(lexer.analisar());
        parser.analisar();
        return SourceState::Complete;
    }
    catch (const std::exception& error)
    {
        const std::string message = error.what();
        const bool atEnd = message.find("Encontrado: \"\"") != std::string::npos;
        const bool missingCloser = message.find("Esperado '}'") != std::string::npos ||
            message.find("Esperado ')'") != std::string::npos ||
            message.find("Esperado ']'") != std::string::npos ||
            message.find("ao final") != std::string::npos;
        const bool unfinishedString = message.find("String nao finalizada") != std::string::npos;
        return (unfinishedString || (atEnd && missingCloser)) ? SourceState::Incomplete : SourceState::Invalid;
    }
}
