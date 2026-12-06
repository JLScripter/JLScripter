#include "diagnostics/jerror.hpp"
#include "diagnostics/runtime_error.hpp"
#include "application/cli/console.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <regex>
#include <sstream>
#include <vector>

namespace {
    bool contem(const std::string & texto, const std::string & termo) {
        return texto.find(termo) != std::string::npos;
    }

    std::vector < std::string > linhasDo(const std::string & codigo) {
        std::vector < std::string > linhas;
        std::stringstream entrada(codigo);
        std::string linha;
        while (std::getline(entrada, linha))
        linhas.push_back(linha);
        return linhas;
    }

    std::string minusculo(std::string texto) {
        std::transform(texto.begin(), texto.end(), texto.begin(),
            [](unsigned char c) {
                return static_cast < char >(std::tolower(c));
            });
        return texto;
    }
}

JLErrorDiagnostic JLError::analisar(const JLRuntimeError & error, const std::string & arquivo) {
    JLErrorDiagnostic diagnostic;
    diagnostic.code = error.code;
    diagnostic.mensagem = error.what();
    diagnostic.arquivo = arquivo.empty()?"<terminal>": arquivo;
    diagnostic.funcao = error.function;
    diagnostic.parametro = error.parameter;
    diagnostic.esperado = error.expected;
    diagnostic.recebido = error.received;
    diagnostic.valor = error.value;
    diagnostic.causa = error.cause;
    if (error.sourceLine > 0) {
        if (error.sourceIsData)
            diagnostic.arquivo = error.sourceFile.empty()?"<dados>": error.sourceFile;
        diagnostic.linha = error.sourceLine;
        diagnostic.coluna = error.sourceColumn;
        diagnostic.dataDocument = error.sourceIsData;
    }
    if (error.code == JLErrorCode::UI_STYLE && contem(diagnostic.mensagem, "UIStyleSelectorError:")) {
        diagnostic.explicacao = error.cause.empty()
            ? "A regra de estilo possui um seletor malformado ou o bloco do seletor nao comeca no ponto esperado."
            : error.cause;
        diagnostic.sugestao = error.hint.empty()
            ? "Use um seletor valido e abra o bloco com '{', por exemplo .card-purple { color = \"white\" }."
            : error.hint;
        return diagnostic;
    }
    diagnostic.explicacao = "A operacao nao cumpriu o contrato declarado pelo runtime.";
    diagnostic.sugestao = error.hint.empty()?"Confira a funcao e o parametro indicados.": error.hint;
    return diagnostic;
}

JLErrorDiagnostic JLError::analisar(const std::string & mensagem, const std::string & arquivo) {
    JLErrorDiagnostic erro;
    erro.code = JLErrorCode::INTERNAL;
    erro.mensagem = mensagem;
    erro.arquivo = arquivo.empty()?"<terminal>": arquivo;
    erro.explicacao = "A execucao foi interrompida antes de concluir o programa.";
    erro.sugestao = "Revise o trecho indicado e tente novamente.";

    std::smatch correspondencia;
    if (std::regex_search(mensagem, correspondencia, std::regex("Linha ([0-9]+)")))
    erro.linha = std::stoi(correspondencia[1].str());

    if (std::regex_search(mensagem, correspondencia, std::regex("Coluna ([0-9]+)")))
    erro.coluna = std::stoi(correspondencia[1].str());

    const std::string normalizada = minusculo(mensagem);
    if (contem(mensagem, "StyleUnitError:")) {
        erro.code = JLErrorCode::STYLE_UNIT;
        erro.explicacao = "A unidade não pertence ao sistema de medidas visuais da JLScript.";
        erro.sugestao = "Use uma unidade registrada, como px, %, vh, vw, rem, em ou pt; consulte docs/UI.md.";
    }
    else if (contem(mensagem, "UIAttributeError:") || contem(mensagem, "UIIdError:")) {
        erro.code = JLErrorCode::UI_ATTRIBUTE;
        erro.explicacao = "O atributo não existe ou não é compatível com esse elemento visual.";
        erro.sugestao = "Confira os atributos permitidos para o elemento e o tipo do valor.";
    }
    else if (contem(mensagem, "UIElementError:")) {
        erro.code = JLErrorCode::UI_ELEMENT;
        erro.explicacao = "A árvore visual contém um elemento ou valor inválido.";
        erro.sugestao = "Use div { text = \"...\" button = \"...\" } dentro de ui().";
    }
    else if (contem(mensagem, "UIStyleError:") || contem(mensagem, "UIStyleSelectorError:")) {
        erro.code = JLErrorCode::UI_STYLE;
        if (contem(mensagem, "UIStyleSelectorError:")) {
            erro.explicacao = "A regra de estilo possui um seletor malformado ou o bloco do seletor nao comeca no ponto esperado.";
            erro.sugestao = "Use um seletor valido e abra o bloco com '{', por exemplo .card-purple { color = \"white\" }.";
        } else {
            erro.explicacao = "O seletor, a unidade ou o valor não pode ser aplicado pela janela nativa.";
            erro.sugestao = "Confira o seletor e as capacidades descritas em docs/UI_COMPATIBILITY.md.";
        }
    }
    else if (contem(mensagem, "UIWindowError:")) {
        erro.code = JLErrorCode::UI_WINDOW;
        erro.explicacao = "A janela não está configurada para esta operação.";
        erro.sugestao = "Crie com ui.janela(), defina ui() e só então chame abrir().";
    }
    else if (contem(mensagem, "UIRendererError:")) {
        erro.code = JLErrorCode::UI_RENDERER;
        if (contem(mensagem, "nao suportad")) {
            erro.explicacao = "O elemento ou recurso visual ainda nao possui implementacao neste renderer.";
            erro.sugestao = "Consulte docs/UI_COMPATIBILITY.md e use os componentes nativos disponiveis.";
            return erro;
        }
        erro.explicacao = "O sistema operacional não conseguiu abrir a interface nativa.";
        erro.sugestao = "Execute em uma sessão Windows com área de trabalho disponível.";
    }
    else if (contem(mensagem, "StylePropertyError:")) {
        erro.code = JLErrorCode::STYLE_PROPERTY;
        erro.explicacao = "A propriedade informada não faz parte do esquema oficial de estilos da JLScript.";
        erro.sugestao = "Use a sugestão apresentada ou consulte a documentação de #style.";
    }
    else if (contem(mensagem, "StyleValueError:") || contem(mensagem, "StyleColorError:")) {
        erro.code = JLErrorCode::STYLE_VALUE;
        erro.explicacao = "O valor não é válido para essa propriedade de estilo.";
        erro.sugestao = "Use o tipo, intervalo ou unidade indicado na mensagem.";
    }
    else if (contem(mensagem, "ArgumentError:")) {
        erro.code = JLErrorCode::ARGUMENT;
        erro.explicacao = "Os argumentos da chamada não correspondem aos parâmetros declarados pela função.";
        erro.sugestao = "Confira nomes, ordem, duplicidade e parâmetros obrigatórios da chamada.";
    }
    else if (contem(mensagem, "AudioUnsupportedError:")) {
        erro.code = JLErrorCode::AUDIO_UNSUPPORTED;
        erro.explicacao = "O formato solicitado exige outro decodificador.";
        erro.sugestao = "Use um arquivo WAV PCM de 8, 16, 24 ou 32 bits.";
    }
    else if (contem(mensagem, "AudioError:") || contem(mensagem, "AudioFileError:") || contem(mensagem, "#audio.")) {
        erro.code = JLErrorCode::AUDIO;
        erro.explicacao = "Falha ao processar o PCM ou acessar o dispositivo de audio.";
        erro.sugestao = "Verifique o arquivo WAV e, para reproducao, o dispositivo de saida.";
    }
    else if (contem(mensagem, "DatabaseError:") || contem(mensagem, "#database")) {
        erro.code = JLErrorCode::DATABASE;
        erro.explicacao = "O SQLite rejeitou a abertura, o comando SQL, os parâmetros ou a transação solicitada.";
        erro.sugestao = "Confira o caminho, o esquema, a sintaxe SQL e se a tabela ou transação já existe.";
    }
    else if (contem(normalizada, "falha ao vincular a porta") ||
        contem(normalizada, "porta http invalida") ||
        contem(normalizada, "address already in use") ||
        contem(normalizada, "address in use")) {
        erro.code = JLErrorCode::PORT_UNAVAILABLE;
        erro.explicacao = "A porta solicitada já está sendo usada por outro processo ou não pode ser aberta.";
        erro.sugestao = "Encerre o processo que usa a porta ou escolha outra: criarApi(3001).";
    }
    else if (contem(mensagem, "Variavel nao encontrada")) {
        erro.code = JLErrorCode::VARIABLE_NOT_FOUND;
        erro.explicacao = "Uma variável foi usada antes de ser declarada neste escopo.";
        erro.sugestao = "Declare a variável com 'va' ou confira se o nome foi escrito corretamente.";
    }
    else if (contem(mensagem, "Modulo oficial inexistente") || contem(mensagem,
        "Biblioteca externa")) {
        erro.code = JLErrorCode::MODULE_NOT_FOUND;
        erro.explicacao = "A biblioteca solicitada não está disponível para este projeto.";
        erro.sugestao = "Confira o nome da biblioteca. Exemplo: '#http', e não '#htpp'.";
    }
    else if (contem(normalizada, "duração") || contem(normalizada, "duracao") ||
        contem(normalizada, "unidade de tempo") || contem(normalizada, "timer exige")) {
        erro.code = JLErrorCode::TYPE;
        erro.explicacao = "O valor informado não representa uma duração válida para a operação de tempo.";
        erro.sugestao = "Use uma quantidade não negativa e uma unidade válida, como 500 ms ou 2 segundos.";
    }
    else if (contem(normalizada, "adb") || contem(normalizada, "android") ||
        contem(normalizada, "bluetooth") || contem(normalizada, "dispositivo") ||
        contem(normalizada, "conexão") || contem(normalizada, "conexao") ||
        contem(normalizada, "connection") ||
        contem(normalizada, "endereço ip") || contem(normalizada, "endereco ip") ||
        contem(normalizada, "porta inválida") || contem(normalizada, "porta invalida")) {
        erro.code = JLErrorCode::DEVICE_CONNECTION;
        erro.explicacao = "A conexão com o dispositivo não está disponível, autorizada ou compatível com a operação solicitada.";
        erro.sugestao = "Confira o transporte, o identificador, a autorização do aparelho e a disponibilidade do ADB/Bluetooth.";
    }
    else if (contem(mensagem, "Funcao nao encontrada") || contem(mensagem,
        "Metodo") || contem(mensagem, "Membro")) {
        erro.code = JLErrorCode::FUNCTION_NOT_FOUND;
        erro.explicacao = "A função ou método chamado não existe no contexto atual.";
        erro.sugestao = "Confira a grafia e importe ou declare a função antes de usá-la.";
    }
    else if (contem(mensagem, "Esperado") || contem(mensagem, "Expressao inesperada") ||
        contem(mensagem, "Encontrado:") || contem(mensagem, "Sintaxe removida") ||
        contem(mensagem, "String nao finalizada")) {
        erro.code = JLErrorCode::SYNTAX;
        erro.explicacao = "A estrutura do código não corresponde à sintaxe esperada pela JLScript.";
        erro.sugestao = "Verifique parênteses, chaves, aspas e separadores próximos ao marcador.";
    }
    else if (contem(mensagem, "Arquivo nao encontrado")) {
        erro.code = JLErrorCode::FILE_NOT_FOUND;
        erro.explicacao = "O arquivo informado não existe ou não pode ser aberto.";
        erro.sugestao = "Confira o caminho e o nome do arquivo .jls.";
    }
    return erro;
}

std::string JLError::identificador(JLErrorCode codigo) {
    switch (codigo) {
        case JLErrorCode::VARIABLE_NOT_FOUND:
        return "JL001";
        case JLErrorCode::MODULE_NOT_FOUND:
        return "JL002";
        case JLErrorCode::SYNTAX:
        return "JL003";
        case JLErrorCode::TYPE:
        return "JL004";
        case JLErrorCode::FILE_NOT_FOUND:
        return "JL005";
        case JLErrorCode::API_NOT_FOUND:
        return "JL006";
        case JLErrorCode::HTTP:
        return "JL007";
        case JLErrorCode::PORT_UNAVAILABLE:
        return "JL601";
        case JLErrorCode::DEVICE_CONNECTION:
        return "JL701";
        case JLErrorCode::INVALID_IMPORT:
        return "JL008";
        case JLErrorCode::FUNCTION_NOT_FOUND:
        return "JL009";
        case JLErrorCode::ARGUMENT:
        return "JL013";
        case JLErrorCode::FLOW_TYPE: return "JL-FLOW-001";
        case JLErrorCode::FLOW_STAGE: return "JL-FLOW-002";
        case JLErrorCode::FLOW_EXTRACT: return "JL-FLOW-003";
        case JLErrorCode::CALC_SYNTAX: return "JL-CALC-001";
        case JLErrorCode::CALC_DOMAIN: return "JL-CALC-002";
        case JLErrorCode::CALC_TYPE: return "JL-CALC-003";
        case JLErrorCode::CALC_UNSUPPORTED: return "JL-CALC-004";
        case JLErrorCode::CALC_RESOURCE: return "JL-CALC-005";
        case JLErrorCode::CALC_CONVERGENCE: return "JL-CALC-006";
        case JLErrorCode::STYLE_PROPERTY:
        return "JL801";
        case JLErrorCode::STYLE_VALUE:
        return "JL802";
        case JLErrorCode::STYLE_UNIT:
        return "JL803";
        case JLErrorCode::UI_ELEMENT:
        return "JL901";
        case JLErrorCode::UI_STYLE:
        return "JL902";
        case JLErrorCode::UI_WINDOW:
        return "JL903";
        case JLErrorCode::UI_RENDERER:
        return "JL904";
        case JLErrorCode::UI_ATTRIBUTE:
        return "JL905";
        case JLErrorCode::FILE_OPERATION:
        return "JL852";
        case JLErrorCode::AUDIO: return "JL850";
        case JLErrorCode::AUDIO_UNSUPPORTED: return "JL851";
        case JLErrorCode::DATABASE:
        return "JL860";
        case JLErrorCode::PACKAGE_NOT_FOUND:
        return "JL870";
        case JLErrorCode::PACKAGE_VERSION:
        return "JL871";
        case JLErrorCode::PACKAGE_MANIFEST:
        return "JL872";
        case JLErrorCode::PACKAGE_HASH:
        return "JL873";
        case JLErrorCode::PACKAGE_DEPENDENCY:
        return "JL874";
        case JLErrorCode::PACKAGE_CYCLE:
        return "JL875";
        case JLErrorCode::PACKAGE_PLATFORM:
        return "JL876";
        case JLErrorCode::PACKAGE_DOWNLOAD:
        return "JL877";
        case JLErrorCode::PACKAGE_EXTRACTION:
        return "JL878";
        case JLErrorCode::PACKAGE_REGISTRATION:
        return "JL879";
        case JLErrorCode::PACKAGE_CORRUPT:
        return "JL880";
        case JLErrorCode::PROVIDER_MISSING:
        return "JL881";
        case JLErrorCode::DRIVER_INCOMPATIBLE:
        return "JL882";
        default:
        return "JL010";
    }
}

std::string JLError::titulo(JLErrorCode codigo) {
    switch (codigo) {
        case JLErrorCode::VARIABLE_NOT_FOUND:
        return "Variável não encontrada";
        case JLErrorCode::MODULE_NOT_FOUND:
        return "Biblioteca inexistente";
        case JLErrorCode::SYNTAX:
        return "Erro de sintaxe";
        case JLErrorCode::TYPE:
        return "Duração inválida";
        case JLErrorCode::FUNCTION_NOT_FOUND:
        return "Função inexistente";
        case JLErrorCode::ARGUMENT:
        return "Argumentos inválidos";
        case JLErrorCode::FLOW_TYPE: return "Tipo incompatível no pipeline";
        case JLErrorCode::FLOW_STAGE: return "Etapa inválida no pipeline";
        case JLErrorCode::FLOW_EXTRACT: return "Extração inválida";
        case JLErrorCode::CALC_SYNTAX: return "Expressao matematica invalida";
        case JLErrorCode::CALC_DOMAIN: return "Dominio matematico invalido";
        case JLErrorCode::CALC_TYPE: return "Tipo matematico incompativel";
        case JLErrorCode::CALC_UNSUPPORTED: return "Operacao matematica nao suportada";
        case JLErrorCode::CALC_RESOURCE: return "Limite matematico excedido";
        case JLErrorCode::CALC_CONVERGENCE: return "Falha de convergencia";
        case JLErrorCode::STYLE_PROPERTY:
        return "Propriedade de estilo inválida";
        case JLErrorCode::STYLE_VALUE:
        return "Valor de estilo inválido";
        case JLErrorCode::STYLE_UNIT:
        return "Unidade de estilo inválida";
        case JLErrorCode::UI_ELEMENT:
        return "Elemento visual inválido";
        case JLErrorCode::UI_STYLE:
        return "Estilo visual inválido";
        case JLErrorCode::UI_WINDOW:
        return "Janela inválida";
        case JLErrorCode::UI_RENDERER:
        return "Falha na janela nativa";
        case JLErrorCode::UI_ATTRIBUTE:
        return "Atributo visual inválido";
        case JLErrorCode::FILE_OPERATION:
        return "Falha de arquivo";
        case JLErrorCode::AUDIO: return "Falha de �udio";
        case JLErrorCode::AUDIO_UNSUPPORTED: return "Formato de �udio n�o suportado";
        case JLErrorCode::DATABASE:
        return "Falha no banco de dados";
        case JLErrorCode::PACKAGE_NOT_FOUND:
        return "Pacote nao encontrado";
        case JLErrorCode::PACKAGE_VERSION:
        return "Versao de pacote incompativel";
        case JLErrorCode::PACKAGE_MANIFEST:
        return "Manifesto de pacote invalido";
        case JLErrorCode::PACKAGE_HASH:
        return "Integridade do pacote invalida";
        case JLErrorCode::PACKAGE_DEPENDENCY:
        return "Dependencias incompativeis";
        case JLErrorCode::PACKAGE_CYCLE:
        return "Dependencia circular";
        case JLErrorCode::PACKAGE_PLATFORM:
        return "Plataforma incompativel";
        case JLErrorCode::PACKAGE_DOWNLOAD:
        return "Falha ao obter pacote";
        case JLErrorCode::PACKAGE_EXTRACTION:
        return "Falha ao extrair pacote";
        case JLErrorCode::PACKAGE_REGISTRATION:
        return "Falha na transacao de pacotes";
        case JLErrorCode::PACKAGE_CORRUPT:
        return "Pacote corrompido";
        case JLErrorCode::PROVIDER_MISSING:
        return "Provider nao instalado";
        case JLErrorCode::DRIVER_INCOMPATIBLE:
        return "Driver incompativel";
        case JLErrorCode::FILE_NOT_FOUND:
        return "Arquivo não encontrado";
        case JLErrorCode::PORT_UNAVAILABLE:
        return "Porta indisponível";
        case JLErrorCode::DEVICE_CONNECTION:
        return "Conexão com dispositivo";
        default:
        return "Erro interno da linguagem";
    }
}

void JLError::salvarUltimoErro(const JLErrorDiagnostic & erro, const std::string & codigo) {
    namespace fs = std::filesystem;
    const fs::path cache = fs::current_path() / ".jls-cache";
    std::error_code erroSistema;
    fs::create_directories(cache, erroSistema);
    if (erroSistema)
    return;

    std::ofstream arquivo(cache / "last-error.txt", std::ios::binary);
    if (!arquivo)
    return;

    arquivo << "codigo=" << identificador(erro.code) << "\n"
    << "mensagem=" << erro.mensagem << "\n"
    << "explicacao=" << erro.explicacao << "\n"
    << "sugestao=" << erro.sugestao << "\n"
    << "arquivo=" << erro.arquivo << "\n"
    << "linha=" << erro.linha << "\n"
    << "coluna=" << erro.coluna << "\n"
    << "--- fonte ---\n"
    << codigo;
}

void JLError::renderizar(const JLErrorDiagnostic & erro, const std::string & codigo) {
    if (erro.code >= JLErrorCode::PACKAGE_NOT_FOUND && erro.code <= JLErrorCode::DRIVER_INCOMPATIBLE) {
        std::cerr << "\n✗ " << identificador(erro.code) << " — " << titulo(erro.code)
        << "\nMotivo: " << erro.mensagem << "\nDica: " << erro.sugestao << "\n\n";
        return;
    }
    if (erro.code == JLErrorCode::DEVICE_CONNECTION) {
        std::string motivo = erro.mensagem;
        const std::string prefixo = "Falha na conexão Android/ADB: ";
        if (motivo.rfind(prefixo, 0) == 0)
        motivo.erase(0, prefixo.size());

        std::cerr << "\n";
        TerminalConsole::erro("JL701 — Não foi possível conectar ao dispositivo");
        std::cerr << "Motivo: " << motivo << "\n";
        std::cerr << "Dica: verifique o IP/porta, ative a depuração USB ou sem fio e aceite a autorização no Android.\n\n";
        return;
    }

    std::ostringstream detalhes;
    detalhes << "Arquivo: " << erro.arquivo << "\n";
    if (erro.linha > 0)
    detalhes << "Linha: " << erro.linha << "\n";
    if (erro.coluna > 0)
    detalhes << "Coluna: " << erro.coluna << "\n";
    const auto linhas = linhasDo(codigo);
    if (!erro.dataDocument && erro.linha > 0 && erro.linha <= static_cast < int >(linhas.size())) {
        const int inicio = std::max(1, erro.linha - 1);
        const int fim = std::min(static_cast < int >(linhas.size()), erro.linha + 1);
        detalhes << "\nTrecho:\n";
        for (int i = inicio; i <= fim; ++i)
        detalhes <<(i == erro.linha?"> ": "  ") << i << " | " << linhas[i - 1] << "\n";
        const int coluna = erro.coluna > 0?erro.coluna: 1;
        detalhes << "    | " << std::string(static_cast < size_t >(coluna - 1), ' ') << "^\n";
    }
    if (!erro.funcao.empty())
    detalhes << "\nFuncao: " << erro.funcao << "()";
    if (!erro.parametro.empty())
    detalhes << "\nParametro: " << erro.parametro;
    if (!erro.esperado.empty())
    detalhes << "\nEsperado: " << erro.esperado;
    if (!erro.recebido.empty())
    detalhes << "\nRecebido: " << erro.recebido;
    if (!erro.valor.empty())
    detalhes << "\nValor: " << erro.valor;
    if (!erro.causa.empty())
    detalhes << "\nCausa: " << erro.causa;
    detalhes << "\nMensagem: " << erro.mensagem
    << "\nExplicacao: " << erro.explicacao
    << "\nSugestao: " << erro.sugestao
    << "\nDocumentacao: https://jlscript.dev/errors/" << identificador(erro.code);
    std::cerr << "\n";
    TerminalConsole::caixa(identificador(erro.code) + " - " + titulo(erro.code), detalhes.str(),
        ColorToken::Error, std::cerr);
    std::cerr << "\n";
}
