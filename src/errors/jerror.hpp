#pragma once

#include <string>

enum class JLErrorCode
{
    VARIABLE_NOT_FOUND,
    MODULE_NOT_FOUND,
    SYNTAX,
    TYPE,
    FILE_NOT_FOUND,
    API_NOT_FOUND,
    HTTP,
    PORT_UNAVAILABLE,
    DEVICE_CONNECTION,
    INVALID_IMPORT,
    FUNCTION_NOT_FOUND,
    ARGUMENT,
    STYLE_PROPERTY,
    STYLE_VALUE,
    STYLE_UNIT,
    UI_ELEMENT,
    UI_STYLE,
    UI_WINDOW,
    UI_RENDERER,
    UI_ATTRIBUTE,
    AUDIO,
    AUDIO_UNSUPPORTED,
    INTERNAL
};

struct JLErrorDiagnostic
{
    JLErrorCode code;
    std::string mensagem;
    std::string explicacao;
    std::string sugestao;
    std::string arquivo;
    int linha = 0;
    int coluna = 0;
};

class JLError
{
public:
    static JLErrorDiagnostic analisar(const std::string &mensagem, const std::string &arquivo);
    static void renderizar(const JLErrorDiagnostic &erro, const std::string &codigo);
    static void salvarUltimoErro(const JLErrorDiagnostic &erro, const std::string &codigo);

private:
    static std::string identificador(JLErrorCode codigo);
    static std::string titulo(JLErrorCode codigo);
};
