#pragma once

#include <string>
class JLRuntimeError;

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
    AUDIO, AUDIO_UNSUPPORTED,
    DATABASE = 22,
    PACKAGE_NOT_FOUND,
    PACKAGE_VERSION,
    PACKAGE_MANIFEST,
    PACKAGE_HASH,
    PACKAGE_DEPENDENCY,
    PACKAGE_CYCLE,
    PACKAGE_PLATFORM,
    PACKAGE_DOWNLOAD,
    PACKAGE_EXTRACTION,
    PACKAGE_REGISTRATION,
    PACKAGE_CORRUPT,
    PROVIDER_MISSING,
    DRIVER_INCOMPATIBLE,
    INTERNAL,
    FILE_OPERATION,
    FLOW_TYPE,
    FLOW_STAGE,
    FLOW_EXTRACT,
    CALC_SYNTAX, CALC_DOMAIN, CALC_TYPE, CALC_UNSUPPORTED, CALC_RESOURCE, CALC_CONVERGENCE
};

struct JLErrorDiagnostic
{
    JLErrorCode code = JLErrorCode::INTERNAL;
    std::string mensagem;
    std::string explicacao;
    std::string sugestao;
    std::string arquivo;
    int linha = 0;
    int coluna = 0;
    bool dataDocument = false;
    std::string funcao;
    std::string parametro;
    std::string esperado;
    std::string recebido;
    std::string valor;
    std::string causa;
};

class JLError
{
public:
    static JLErrorDiagnostic analisar(const std::string &mensagem, const std::string &arquivo);
    static JLErrorDiagnostic analisar(const JLRuntimeError &erro, const std::string &arquivo);
    static std::string identificador(JLErrorCode codigo);
    static void renderizar(const JLErrorDiagnostic &erro, const std::string &codigo);
    static void salvarUltimoErro(const JLErrorDiagnostic &erro, const std::string &codigo);

private:
    static std::string titulo(JLErrorCode codigo);
};
