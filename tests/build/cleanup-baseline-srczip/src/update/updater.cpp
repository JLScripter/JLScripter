#include "updater.hpp"

#include "../cli/console.hpp"
#include "jls_version.hpp"

#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#endif

namespace fs = std::filesystem;

namespace
{
//============================================================
// URL do manifesto oficial
//============================================================

// Permite sobrescrever a fonte da atualizacao (teste/desenvolvimento).
// Aceita uma URL https:// ou um caminho local para testes offline.
std::string fonteManifesto()
{
    if (const char* configurado = std::getenv("JLS_UPDATE_MANIFEST"))
        return configurado;
    return "https://raw.githubusercontent.com/eohlczinn/JLScript/main/installer/release-assets.json";
}

//============================================================
// Extração minima de JSON (apenas leitura, sem parser completo)
//============================================================

std::string extrairJsonString(const std::string& texto, const std::string& chave)
{
    const std::string alvo = "\"" + chave + "\"";
    const size_t pos = texto.find(alvo);
    if (pos == std::string::npos) return "";
    size_t i = pos + alvo.size();
    while (i < texto.size() && (texto[i] == ' ' || texto[i] == '\t' || texto[i] == ':')) ++i;
    if (i >= texto.size() || texto[i] != '"') return "";
    ++i;
    std::string valor;
    while (i < texto.size() && texto[i] != '"')
    {
        if (texto[i] == '\\' && i + 1 < texto.size())
        {
            ++i;
            valor += (texto[i] == 'n') ? '\n' : texto[i];
        }
        else
        {
            valor += texto[i];
        }
        ++i;
    }
    return valor;
}

// Retorna o objeto JSON { ... } que contem "platform": "<plataforma>".
// Tolerante a espacos/colunas variaveis entre a chave e o valor.
std::string objetoDaPlataforma(const std::string& texto, const std::string& plataforma)
{
    const std::string chave = "\"platform\"";
    size_t pos = 0;
    bool encontrou = false;
    while (!encontrou)
    {
        pos = texto.find(chave, pos);
        if (pos == std::string::npos) return "";
        size_t i = pos + chave.size();
        while (i < texto.size() && (texto[i] == ' ' || texto[i] == '\t')) ++i;
        if (i >= texto.size() || texto[i] != ':') { pos += chave.size(); continue; }
        ++i;
        while (i < texto.size() && (texto[i] == ' ' || texto[i] == '\t')) ++i;
        if (i >= texto.size() || texto[i] != '"') { pos += chave.size(); continue; }
        ++i;
        if (i + plataforma.size() <= texto.size() &&
            texto.compare(i, plataforma.size(), plataforma) == 0)
        {
            encontrou = true;
        }
        else
        {
            pos += chave.size();
        }
    }
    size_t inicio = pos;
    while (inicio > 0 && texto[inicio] != '{') --inicio;
    size_t profundidade = 0;
    size_t fim = inicio;
    for (size_t i = inicio; i < texto.size(); ++i)
    {
        if (texto[i] == '{') ++profundidade;
        else if (texto[i] == '}')
        {
            --profundidade;
            if (profundidade == 0)
            {
                fim = i;
                break;
            }
        }
    }
    return texto.substr(inicio, fim - inicio + 1);
}

//============================================================
// HTTP (Windows: WinHTTP)
//============================================================

struct HttpResultado
{
    int status = 0;
    std::string corpo;
    std::string erro;
};

std::wstring paraWide(const std::string& texto)
{
    const int tamanho = MultiByteToWideChar(CP_UTF8, 0, texto.c_str(), -1, nullptr, 0);
    std::wstring resultado(tamanho > 0 ? static_cast<size_t>(tamanho) - 1 : 0, L'\0');
    if (tamanho > 0)
        MultiByteToWideChar(CP_UTF8, 0, texto.c_str(), -1, resultado.data(), tamanho);
    return resultado;
}

HttpResultado requisitarHttps(const std::string& endereco, size_t limiteBytes)
{
#ifdef _WIN32
    HttpResultado resultado;
    const std::wstring url = paraWide(endereco);

    wchar_t host[512]{};
    wchar_t caminho[4096]{};
    wchar_t extra[4096]{};
    URL_COMPONENTS partes{};
    partes.dwStructSize = sizeof(partes);
    partes.lpszHostName = host; partes.dwHostNameLength = 511;
    partes.lpszUrlPath = caminho; partes.dwUrlPathLength = 4095;
    partes.lpszExtraInfo = extra; partes.dwExtraInfoLength = 4095;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &partes))
    {
        resultado.erro = "URL invalida.";
        return resultado;
    }

    const std::wstring agente = std::wstring(L"JLScript-Updater/") + paraWide(JLS_VERSION);
    HINTERNET sessao = WinHttpOpen(agente.c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!sessao)
    {
        resultado.erro = "Nao foi possivel iniciar a conexao HTTPS.";
        return resultado;
    }
    WinHttpSetTimeouts(sessao, 10000, 10000, 20000, 60000);

    HINTERNET conexao = WinHttpConnect(sessao, std::wstring(host, partes.dwHostNameLength).c_str(), partes.nPort, 0);
    if (!conexao)
    {
        WinHttpCloseHandle(sessao);
        resultado.erro = "Nao foi possivel conectar ao servidor.";
        return resultado;
    }

    std::wstring rota(caminho, partes.dwUrlPathLength);
    rota += std::wstring(extra, partes.dwExtraInfoLength);
    if (rota.empty()) rota = L"/";

    HINTERNET requisicao = WinHttpOpenRequest(conexao, L"GET", rota.c_str(), nullptr, WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!requisicao)
    {
        WinHttpCloseHandle(conexao);
        WinHttpCloseHandle(sessao);
        resultado.erro = "Nao foi possivel preparar a requisicao.";
        return resultado;
    }

    if (!WinHttpSendRequest(requisicao, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(requisicao, nullptr))
    {
        const DWORD codigo = GetLastError();
        WinHttpCloseHandle(requisicao);
        WinHttpCloseHandle(conexao);
        WinHttpCloseHandle(sessao);
        resultado.erro = "Falha de rede (" + std::to_string(codigo) + ").";
        return resultado;
    }

    DWORD status = 0;
    DWORD tamanhoStatus = sizeof(status);
    WinHttpQueryHeaders(requisicao, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX, &status, &tamanhoStatus, WINHTTP_NO_HEADER_INDEX);
    resultado.status = static_cast<int>(status);

    std::string corpo;
    DWORD disponivel = 0;
    while (WinHttpQueryDataAvailable(requisicao, &disponivel) && disponivel > 0 &&
           corpo.size() < limiteBytes)
    {
        std::string bloco(disponivel, '\0');
        DWORD lido = 0;
        if (!WinHttpReadData(requisicao, bloco.data(), disponivel, &lido)) break;
        corpo.append(bloco.data(), lido);
    }
    resultado.corpo = std::move(corpo);

    WinHttpCloseHandle(requisicao);
    WinHttpCloseHandle(conexao);
    WinHttpCloseHandle(sessao);
    return resultado;
#else
    HttpResultado resultado;
    resultado.erro = "Update via rede ainda nao implementado neste sistema operacional.";
    return resultado;
#endif
}

//============================================================
// Leitura do manifesto (arquivo local ou HTTPS)
//============================================================

bool lerManifesto(const std::string& fonte, std::string& corpo, std::string& erro)
{
    // Fonte local (testes offline): JLS_UPDATE_MANIFEST pode ser um caminho.
    {
        std::error_code ec;
        const fs::path local(fonte);
        if (!fonte.empty() && fs::is_regular_file(local, ec))
        {
            std::ifstream entrada(local, std::ios::binary);
            if (!entrada)
            {
                erro = "Nao foi possivel ler o manifesto local: " + fonte;
                return false;
            }
            std::stringstream ss;
            ss << entrada.rdbuf();
            corpo = ss.str();
            return true;
        }
    }

    if (fonte.rfind("https://", 0) != 0)
    {
        erro = "Fonte de atualizacao invalida: " + fonte;
        return false;
    }

    const HttpResultado resposta = requisitarHttps(fonte, 4 * 1024 * 1024);
    if (!resposta.erro.empty() || resposta.status != 200)
    {
        erro = "Falha ao obter o manifesto oficial (status " + std::to_string(resposta.status) + ").";
        return false;
    }
    corpo = resposta.corpo;
    return true;
}

//============================================================
// SHA256 via BCrypt
//============================================================

std::string sha256EmHex(const fs::path& arquivo)
{
#ifdef _WIN32
    std::ifstream entrada(arquivo, std::ios::binary);
    if (!entrada) return "";

    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return "";
    if (BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) != 0)
    {
        BCryptCloseAlgorithmProvider(alg, 0);
        return "";
    }

    char bloco[1 << 16];
    while (entrada)
    {
        entrada.read(bloco, sizeof(bloco));
        const std::streamsize lido = entrada.gcount();
        if (lido > 0)
            BCryptHashData(hash, reinterpret_cast<PUCHAR>(bloco), static_cast<ULONG>(lido), 0);
    }

    BYTE resumo[32]{};
    BCryptFinishHash(hash, resumo, sizeof(resumo), 0);
    BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(alg, 0);

    static constexpr char hex[] = "0123456789abcdef";
    std::string resultado;
    resultado.reserve(64);
    for (BYTE byte : resumo)
    {
        resultado += hex[byte >> 4];
        resultado += hex[byte & 0x0F];
    }
    return resultado;
#else
    return "";
#endif
}

std::string minusculo(std::string texto)
{
    for (char& c : texto)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return texto;
}

//============================================================
// Download com progresso
//============================================================

bool baixarInstalador(const std::string& url, const fs::path& destino)
{
#ifdef _WIN32
    const std::wstring urlW = paraWide(url);

    wchar_t host[512]{};
    wchar_t caminho[4096]{};
    wchar_t extra[4096]{};
    URL_COMPONENTS partes{};
    partes.dwStructSize = sizeof(partes);
    partes.lpszHostName = host; partes.dwHostNameLength = 511;
    partes.lpszUrlPath = caminho; partes.dwUrlPathLength = 4095;
    partes.lpszExtraInfo = extra; partes.dwExtraInfoLength = 4095;
    if (!WinHttpCrackUrl(urlW.c_str(), 0, 0, &partes)) return false;

    const std::wstring agenteDownload = std::wstring(L"JLScript-Updater/") + paraWide(JLS_VERSION);
    HINTERNET sessao = WinHttpOpen(agenteDownload.c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!sessao) return false;
    WinHttpSetTimeouts(sessao, 15000, 15000, 30000, 0); // 0 = sem limite de recepcao

    HINTERNET conexao = WinHttpConnect(sessao, std::wstring(host, partes.dwHostNameLength).c_str(), partes.nPort, 0);
    if (!conexao)
    {
        WinHttpCloseHandle(sessao);
        return false;
    }
    std::wstring rota(caminho, partes.dwUrlPathLength);
    rota += std::wstring(extra, partes.dwExtraInfoLength);
    if (rota.empty()) rota = L"/";

    HINTERNET requisicao = WinHttpOpenRequest(conexao, L"GET", rota.c_str(), nullptr, WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!requisicao ||
        !WinHttpSendRequest(requisicao, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(requisicao, nullptr))
    {
        if (requisicao) WinHttpCloseHandle(requisicao);
        WinHttpCloseHandle(conexao);
        WinHttpCloseHandle(sessao);
        return false;
    }

    DWORD status = 0;
    DWORD tamanhoStatus = sizeof(status);
    WinHttpQueryHeaders(requisicao, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX, &status, &tamanhoStatus, WINHTTP_NO_HEADER_INDEX);
    if (status != 200)
    {
        WinHttpCloseHandle(requisicao);
        WinHttpCloseHandle(conexao);
        WinHttpCloseHandle(sessao);
        TerminalConsole::erro("Download falhou (status " + std::to_string(status) + ").");
        return false;
    }

    DWORD total = 0;
    DWORD tamanhoTotal = sizeof(total);
    WinHttpQueryHeaders(requisicao, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX, &total, &tamanhoTotal, WINHTTP_NO_HEADER_INDEX);

    std::error_code ec;
    fs::create_directories(destino.parent_path(), ec);
    HANDLE arquivo = CreateFileW(destino.wstring().c_str(), GENERIC_WRITE, 0, nullptr,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (arquivo == INVALID_HANDLE_VALUE)
    {
        WinHttpCloseHandle(requisicao);
        WinHttpCloseHandle(conexao);
        WinHttpCloseHandle(sessao);
        return false;
    }

    long long baixado = 0;
    int ultimoPercentual = -1;
    DWORD disponivel = 0;
    std::string bloco;
    while (WinHttpQueryDataAvailable(requisicao, &disponivel) && disponivel > 0)
    {
        bloco.resize(disponivel);
        DWORD lido = 0;
        if (!WinHttpReadData(requisicao, bloco.data(), disponivel, &lido)) break;
        DWORD escrito = 0;
        if (!WriteFile(arquivo, bloco.data(), lido, &escrito, nullptr)) break;
        baixado += escrito;

        if (total > 0)
        {
            const int percentual = static_cast<int>(baixado * 100 / total);
            if (percentual != ultimoPercentual && percentual % 5 == 0)
            {
                std::cout << "\r  Baixando... " << percentual << "% (" << (baixado / 1024) << " KB)" << std::flush;
                ultimoPercentual = percentual;
            }
        }
    }
    std::cout << "\r  Baixando... 100% (" << (baixado / 1024) << " KB)\n" << std::flush;

    CloseHandle(arquivo);
    WinHttpCloseHandle(requisicao);
    WinHttpCloseHandle(conexao);
    WinHttpCloseHandle(sessao);
    return fs::file_size(destino, ec) > 0;
#else
    (void)url; (void)destino;
    return false;
#endif
}

void iniciarInstalador(const fs::path& instalador)
{
#ifdef _WIN32
    const std::wstring comando = L"\"" + instalador.wstring() + L"\" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART";
    wchar_t* buffer = new wchar_t[comando.size() + 1];
    wcscpy(buffer, comando.c_str());
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(nullptr, buffer, nullptr, nullptr, FALSE, DETACHED_PROCESS, nullptr, nullptr, &si, &pi))
    {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    delete[] buffer;
#endif
}
}

namespace Updater
{
//============================================================
// Comparacao de versoes
//============================================================

int compararVersoes(const std::string& a, const std::string& b)
{
    std::string x = a, y = b;
    if (!x.empty() && (x[0] == 'v' || x[0] == 'V')) x.erase(0, 1);
    if (!y.empty() && (y[0] == 'v' || y[0] == 'V')) y.erase(0, 1);

    std::vector<int> pa, pb;
    auto dividir = [](const std::string& texto, std::vector<int>& partes)
    {
        std::string corrente;
        for (char c : texto)
        {
            if (c == '.')
            {
                partes.push_back(corrente.empty() ? 0 : std::atoi(corrente.c_str()));
                corrente.clear();
            }
            else if (std::isdigit(static_cast<unsigned char>(c)))
            {
                corrente += c;
            }
        }
        partes.push_back(corrente.empty() ? 0 : std::atoi(corrente.c_str()));
    };
    dividir(x, pa);
    dividir(y, pb);

    const size_t quantidade = std::max(pa.size(), pb.size());
    for (size_t i = 0; i < quantidade; ++i)
    {
        const int va = i < pa.size() ? pa[i] : 0;
        const int vb = i < pb.size() ? pb[i] : 0;
        if (va < vb) return -1;
        if (va > vb) return 1;
    }
    return 0;
}

//============================================================
// Verificacao
//============================================================

namespace
{
// Interpreta o conteudo de release-assets.json e preenche a info.
// Retorna false se a versao do manifesto nao puder ser lida.
bool interpretarManifesto(const std::string& manifesto, Updater::AtualizacaoInfo& info)
{
    const std::string versaoDisponivel = extrairJsonString(manifesto, "version");
    if (versaoDisponivel.empty()) return false;

    info.versaoDisponivel = versaoDisponivel;
    if (Updater::compararVersoes(info.versaoAtual, versaoDisponivel) >= 0)
        return true; // ja esta na versao do manifesto

    // Versao mais nova publicada: procura o instalador windows-x64 no manifesto.
    const std::string plataforma = objetoDaPlataforma(manifesto, "windows-x64");
    if (!plataforma.empty())
    {
        info.urlInstalador = extrairJsonString(plataforma, "url");
        info.sha256 = minusculo(extrairJsonString(plataforma, "sha256"));
        info.nomeInstalador = extrairJsonString(plataforma, "installer");
        if (info.nomeInstalador.empty())
            info.nomeInstalador = extrairJsonString(plataforma, "name");
    }

    if (info.urlInstalador.empty())
    {
        info.observacao = "Nova versao encontrada, mas o instalador windows-x64 nao foi localizado no manifesto. "
            "Acesse https://github.com/eohlczinn/JLScript/releases/latest";
        return true;
    }

    info.disponivel = true;
    return true;
}
}

AtualizacaoInfo verificar()
{
    AtualizacaoInfo info;
    info.versaoAtual = JLS_VERSION;

    // 1) Manifesto commitado no repositorio (installer/release-assets.json).
    const std::string fonte = fonteManifesto();
    std::string manifesto;
    std::string erro;
    if (lerManifesto(fonte, manifesto, erro) && interpretarManifesto(manifesto, info))
    {
        info.ok = true;
        return info;
    }

    // 2) Fallback: ultima release publicada no GitHub.
#ifdef _WIN32
    const HttpResultado release = requisitarHttps(
        "https://api.github.com/repos/eohlczinn/JLScript/releases/latest", 1024 * 1024);
    if (!release.erro.empty() || release.status != 200)
    {
        if (release.status == 404)
        {
            info.ok = true;
            info.observacao = "Nenhuma versao foi publicada ainda no repositorio oficial. "
                "O canal de atualizacao sera ativado quando a primeira versao for publicada.";
            return info;
        }
        info.erro = "Nao foi possivel consultar o repositorio oficial (status " +
            std::to_string(release.status) + ").";
        return info;
    }

    const std::string tag = extrairJsonString(release.corpo, "tag_name");
    if (tag.empty())
    {
        info.erro = "A release oficial nao informou uma versao.";
        return info;
    }
    info.versaoDisponivel = tag;
    if (compararVersoes(info.versaoAtual, tag) >= 0)
    {
        info.ok = true;
        return info;
    }

    // Versao mais nova publicada: tenta baixar o manifesto da propria release.
    const std::string urlManifestoRelease =
        "https://github.com/eohlczinn/JLScript/releases/download/" + tag + "/release-assets.json";
    std::string manifestoRelease;
    std::string erroRelease;
    if (lerManifesto(urlManifestoRelease, manifestoRelease, erroRelease) &&
        interpretarManifesto(manifestoRelease, info))
    {
        info.ok = true;
        return info;
    }

    info.observacao = "Nova versao " + tag + " publicada. "
        "Instale manualmente em: https://github.com/eohlczinn/JLScript/releases/download/" + tag;
    info.ok = true;
    return info;
#else
    info.erro = erro.empty() ? "Nao foi possivel verificar atualizacoes neste sistema." : erro;
    return info;
#endif
}

//============================================================
// Download + verificacao + instalacao
//============================================================

bool baixarEInstalar(const AtualizacaoInfo& info)
{
#ifdef _WIN32
    if (info.urlInstalador.empty())
    {
        TerminalConsole::erro("Nenhum instalador disponivel para download.");
        return false;
    }

    wchar_t tempBase[MAX_PATH]{};
    if (GetTempPathW(MAX_PATH, tempBase) == 0)
        wcscpy(tempBase, L"C:\\Windows\\Temp\\");
    const fs::path pasta = fs::path(tempBase) / "jls-update";
    const fs::path instalador = pasta / info.nomeInstalador;

    std::error_code ec;
    fs::remove(instalador, ec);

    TerminalConsole::info("Baixando instalador oficial...");
    if (!baixarInstalador(info.urlInstalador, instalador))
    {
        TerminalConsole::erro("Falha no download do instalador.");
        return false;
    }

    TerminalConsole::info("Verificando integridade (SHA256)...");
    const std::string calculado = sha256EmHex(instalador);
    if (calculado.empty())
    {
        TerminalConsole::erro("Nao foi possivel calcular o SHA256 do instalador.");
        return false;
    }
    if (!info.sha256.empty() && calculado != info.sha256)
    {
        TerminalConsole::erro("Checksum invalido! O download pode estar corrompido.");
        return false;
    }

    TerminalConsole::sucesso("Instalador verificado: " + info.nomeInstalador);
    TerminalConsole::info("Iniciando a atualizacao completa da JLScript...");
    iniciarInstalador(instalador);
    TerminalConsole::sucesso("Atualizacao iniciada. Feche e reabra o terminal para usar a nova versao.");
    return true;
#else
    (void)info;
    TerminalConsole::info("Em outras plataformas, baixe a versao mais recente em: " + info.urlInstalador);
    return false;
#endif
}
}
