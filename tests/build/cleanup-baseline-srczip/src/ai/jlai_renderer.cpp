#include "jlai_renderer.hpp"

#include "../cli/config_manager.hpp"
#include "../cli/theme/theme_manager.hpp"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <condition_variable>
#include <cstdlib>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_set>

#ifdef _WIN32
#include <windows.h>
#else
#include <cstdio>
#include <unistd.h>
#endif

namespace
{
bool saidaInterativa()
{
#ifdef _WIN32
    const HANDLE saida = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD modo = 0;
    return saida != INVALID_HANDLE_VALUE && GetConsoleMode(saida, &modo) != 0;
#else
    return isatty(fileno(stdout)) != 0;
#endif
}

bool efeitosAtivos()
{
    return saidaInterativa() && std::getenv("JLS_AI_NO_ANIMATION") == nullptr;
}

std::string minusculoAscii(std::string texto)
{
    for (char& caractere : texto)
        caractere = static_cast<char>(std::tolower(static_cast<unsigned char>(caractere)));
    return texto;
}

std::string atividadePara(const std::string& pergunta)
{
    const std::string texto = minusculoAscii(pergunta);
    if (texto.find("format") != std::string::npos) return "Formatando código";
    if (texto.find("arrum") != std::string::npos || texto.find("corrig") != std::string::npos ||
        texto.find("erro") != std::string::npos) return "Analisando erro";
    if (texto.find("arquivo") != std::string::npos) return "Analisando arquivo";
    if (texto.find("exemplo") != std::string::npos || texto.find("cria") != std::string::npos)
        return "Preparando exemplo JLScript";
    return "Pensando";
}

int atrasoDigitacao(const std::string& velocidade)
{
    if (velocidade == "fast") return 1;
    if (velocidade == "slow") return 9;
    return 4;
}

size_t tamanhoUtf8(unsigned char primeiro)
{
    if ((primeiro & 0x80) == 0) return 1;
    if ((primeiro & 0xE0) == 0xC0) return 2;
    if ((primeiro & 0xF0) == 0xE0) return 3;
    if ((primeiro & 0xF8) == 0xF0) return 4;
    return 1;
}

std::string semEmoji(std::string texto)
{
    static const std::string prefixos[] = {"📘 ", "💻 ", "💡 ", "⚠ ", "✓ ", "🔎 ", "🛠 "};
    for (const std::string& prefixo : prefixos)
        if (texto.rfind(prefixo, 0) == 0) return texto.substr(prefixo.size());
    return texto;
}

class IndicadorProcessamento
{
public:
    explicit IndicadorProcessamento(const std::string& atividade)
        : configuracao(ConfigManager::carregar()), rotulo(atividade)
    {
        habilitado = efeitosAtivos() && configuracao.aiSpinner;
        if (!habilitado) return;
        trabalhador = std::thread([this]() {
            std::unique_lock<std::mutex> lock(mutex);
            // Respostas abaixo de 100 ms não piscam nem sofrem atraso artificial.
            if (condicao.wait_for(lock, std::chrono::milliseconds(100), [this] { return encerrado; }))
                return;
            size_t etapa = 0;
            while (!encerrado)
            {
                const std::string pontos((etapa++ % 3) + 1, '.');
                const std::string icone = configuracao.aiEmoji ? "💭 " : "";
                std::cout << "\r"
                          << ThemeManager::aplicar(ColorToken::AI, icone + rotulo + pontos)
                          << "   " << std::flush;
                exibido = true;
                condicao.wait_for(lock, std::chrono::milliseconds(220), [this] { return encerrado; });
            }
        });
    }

    ~IndicadorProcessamento() { encerrar(); }

    void encerrar()
    {
        if (!habilitado) return;
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (encerrado) return;
            encerrado = true;
        }
        condicao.notify_all();
        if (trabalhador.joinable()) trabalhador.join();
        if (exibido)
            std::cout << "\r" << std::string(96, ' ') << "\r" << std::flush;
    }

private:
    JlsConfig configuracao;
    std::string rotulo;
    bool habilitado = false;
    bool encerrado = false;
    bool exibido = false;
    std::mutex mutex;
    std::condition_variable condicao;
    std::thread trabalhador;
};

bool palavraChave(const std::string& palavra)
{
    static const std::unordered_set<std::string> palavras = {
        "va", "let", "ins", "lista", "func", "retorne", "if", "else", "se", "senao",
        "for", "para", "while", "enquanto", "switch", "escolha", "case", "caso",
        "default", "padrao", "import", "importa", "importe", "usar", "true", "false",
        "null", "pare", "break", "continuar", "continue", "api", "biblioteca", "class"
    };
    return palavras.count(palavra) != 0;
}

std::string destacarCodigo(const std::string& linha)
{
    if (ThemeManager::isNoColor()) return linha;
    std::string resultado;
    for (size_t i = 0; i < linha.size();)
    {
        if (i + 1 < linha.size() && linha[i] == '/' && linha[i + 1] == '/')
        {
            resultado += ThemeManager::aplicar(ColorToken::Dim, linha.substr(i));
            break;
        }
        if (linha[i] == '\'' || linha[i] == '"' || linha[i] == '`')
        {
            const char aspas = linha[i];
            size_t fim = i + 1;
            bool escape = false;
            while (fim < linha.size())
            {
                if (!escape && linha[fim] == aspas) { ++fim; break; }
                escape = !escape && linha[fim] == '\\';
                if (linha[fim] != '\\') escape = false;
                ++fim;
            }
            resultado += ThemeManager::aplicar(ColorToken::Success, linha.substr(i, fim - i));
            i = fim;
            continue;
        }
        if (std::isdigit(static_cast<unsigned char>(linha[i])))
        {
            size_t fim = i + 1;
            while (fim < linha.size() && (std::isdigit(static_cast<unsigned char>(linha[fim])) || linha[fim] == '.')) ++fim;
            resultado += ThemeManager::aplicar(ColorToken::Warning, linha.substr(i, fim - i));
            i = fim;
            continue;
        }
        if (std::isalpha(static_cast<unsigned char>(linha[i])) || linha[i] == '_')
        {
            size_t fim = i + 1;
            while (fim < linha.size() && (std::isalnum(static_cast<unsigned char>(linha[fim])) || linha[fim] == '_')) ++fim;
            const std::string palavra = linha.substr(i, fim - i);
            size_t proximo = fim;
            while (proximo < linha.size() && std::isspace(static_cast<unsigned char>(linha[proximo]))) ++proximo;
            if (palavraChave(palavra))
                resultado += ThemeManager::aplicar(ColorToken::Command, palavra);
            else if (proximo < linha.size() && linha[proximo] == '(')
                resultado += ThemeManager::aplicar(ColorToken::Info, palavra);
            else
                resultado += palavra;
            i = fim;
            continue;
        }
        resultado += linha[i++];
    }
    return resultado;
}

std::string formatarLinhaTexto(std::string linha, const JlsConfig& configuracao)
{
    if (!configuracao.aiEmoji) linha = semEmoji(linha);
    std::string resultado;
    bool codigoInline = false;
    for (char caractere : linha)
    {
        if (caractere == '`')
        {
            codigoInline = !codigoInline;
            continue;
        }
        if (codigoInline && !ThemeManager::isNoColor())
            resultado += ThemeManager::aplicar(ColorToken::Command, std::string(1, caractere));
        else
            resultado += caractere;
    }
    return resultado;
}

void imprimirProgressivo(const std::string& texto, int atraso)
{
    if (atraso <= 0)
    {
        std::cout << texto;
        return;
    }
    for (size_t i = 0; i < texto.size();)
    {
        if (texto[i] == '\033')
        {
            const size_t fim = texto.find('m', i);
            const size_t quantidade = fim == std::string::npos ? 1 : fim - i + 1;
            std::cout.write(texto.data() + i, static_cast<std::streamsize>(quantidade));
            i += quantidade;
            continue;
        }
        const size_t tamanho = std::min(tamanhoUtf8(static_cast<unsigned char>(texto[i])), texto.size() - i);
        std::cout.write(texto.data() + i, static_cast<std::streamsize>(tamanho));
        std::cout.flush();
        std::this_thread::sleep_for(std::chrono::milliseconds(atraso));
        i += tamanho;
    }
}
}

JlaiResponse JlaiRenderer::consultar(
    const std::string& pergunta,
    const std::string& contextoAdicional,
    bool debug
)
{
    IndicadorProcessamento indicador(atividadePara(pergunta));
    JlaiResponse resposta = JlaiEngine::consultar(pergunta, contextoAdicional, debug);
    indicador.encerrar();
    return resposta;
}

JlaiResponse JlaiRenderer::explicarUltimoErro()
{
    IndicadorProcessamento indicador("Analisando erro");
    JlaiResponse resposta = JlaiEngine::explicarUltimoErro();
    indicador.encerrar();
    return resposta;
}

void JlaiRenderer::imprimirResposta(const JlaiResponse& resposta)
{
    const JlsConfig configuracao = ConfigManager::carregar();
    const bool comando = resposta.tipoResposta == "command";
    const bool progressivo = !comando && efeitosAtivos() && configuracao.aiTypingEffect;
    const int atrasoNormal = progressivo ? atrasoDigitacao(configuracao.aiTypingSpeed) : 0;
    const int atrasoCodigo = progressivo ? 1 : 0;

    if (comando)
        std::cout << "\n";
    else
        std::cout << "\n" << JlaiEngine::obterAvatar() << "\n\n";
    std::istringstream entrada(resposta.resposta);
    std::string linha;
    bool emCodigo = false;
    while (std::getline(entrada, linha))
    {
        if (linha.rfind("```", 0) == 0)
        {
            emCodigo = !emCodigo;
            continue;
        }
        const std::string renderizada = emCodigo
            ? destacarCodigo(linha)
            : formatarLinhaTexto(linha, configuracao);
        imprimirProgressivo(renderizada, emCodigo ? atrasoCodigo : atrasoNormal);
        std::cout << "\n";
    }
    if (!resposta.debugDetalhe.empty())
    {
        std::cout << ThemeManager::aplicar(ColorToken::Secondary, "[ DEBUG DE DECISÃO ]") << "\n";
        std::cout << resposta.debugDetalhe << "\n";
    }
    std::cout << "\n";
}

bool JlaiRenderer::ehComando(const std::string& entrada)
{
    const size_t inicio = entrada.find_first_not_of(" \t\r\n");
    return inicio != std::string::npos && entrada[inicio] == '.';
}
