#include "application/update/updater.hpp"

#include "application/cli/console.hpp"
#include "network/http/client/http_client.hpp"
#include "jls_version.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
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
#include <softpub.h>
#include <wintrust.h>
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
    return JLS_UPDATE_MANIFEST_URL;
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

std::uint64_t extrairJsonUnsigned(const std::string& texto, const std::string& chave)
{
    const std::string alvo = "\"" + chave + "\"";
    size_t i = texto.find(alvo);
    if (i == std::string::npos) return 0;
    i = texto.find(':', i + alvo.size());
    if (i == std::string::npos) return 0;
    do { ++i; } while (i < texto.size() && std::isspace(static_cast<unsigned char>(texto[i])));
    std::uint64_t valor = 0;
    bool algum = false;
    while (i < texto.size() && std::isdigit(static_cast<unsigned char>(texto[i])))
    {
        const unsigned digito = static_cast<unsigned>(texto[i] - '0');
        if (valor > (UINT64_MAX - digito) / 10) return 0;
        valor = valor * 10 + digito;
        algum = true;
        ++i;
    }
    return algum ? valor : 0;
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

#ifdef _WIN32
std::wstring paraWide(const std::string& texto)
{
    const int tamanho = MultiByteToWideChar(CP_UTF8, 0, texto.c_str(), static_cast<int>(texto.size()), nullptr, 0);
    std::wstring resultado(tamanho > 0 ? static_cast<size_t>(tamanho) : 0, L'\0');
    if (tamanho > 0)
        MultiByteToWideChar(CP_UTF8, 0, texto.c_str(), static_cast<int>(texto.size()), resultado.data(), tamanho);
    return resultado;
}
#endif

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
    const DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    WinHttpSetOption(requisicao, WINHTTP_OPTION_REDIRECT_POLICY,
                     const_cast<DWORD*>(&redirectPolicy), sizeof(redirectPolicy));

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
    while (WinHttpQueryDataAvailable(requisicao, &disponivel) && disponivel > 0)
    {
        if (disponivel > limiteBytes - corpo.size())
        {
            resultado.erro = "Resposta excedeu o limite permitido.";
            corpo.clear();
            break;
        }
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
    const auto resposta = HttpClient::obter(endereco, limiteBytes);
    return {resposta.status, resposta.corpo, resposta.erro};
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
        const fs::path local = fs::u8path(fonte);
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

bool baixarInstalador(const std::string& url, const fs::path& destino,
                      std::uint64_t tamanhoEsperado)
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
    const DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    WinHttpSetOption(requisicao, WINHTTP_OPTION_REDIRECT_POLICY,
                     const_cast<DWORD*>(&redirectPolicy), sizeof(redirectPolicy));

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

    unsigned long long total = 0;
    wchar_t totalTexto[64]{};
    DWORD tamanhoTotal = sizeof(totalTexto);
    if (WinHttpQueryHeaders(requisicao, WINHTTP_QUERY_CONTENT_LENGTH,
            WINHTTP_HEADER_NAME_BY_INDEX, totalTexto, &tamanhoTotal, WINHTTP_NO_HEADER_INDEX))
        total = _wcstoui64(totalTexto, nullptr, 10);
    constexpr std::uint64_t limiteInstalador = 512ULL * 1024ULL * 1024ULL;
    if (tamanhoEsperado == 0 || tamanhoEsperado > limiteInstalador ||
        (total != 0 && total != tamanhoEsperado))
    {
        WinHttpCloseHandle(requisicao); WinHttpCloseHandle(conexao); WinHttpCloseHandle(sessao);
        TerminalConsole::erro("Tamanho do instalador ausente, divergente ou acima do limite de 512 MiB.");
        return false;
    }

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
        if (static_cast<std::uint64_t>(baixado) + lido > tamanhoEsperado) break;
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
    return fs::file_size(destino, ec) == tamanhoEsperado;
#else
    (void)url; (void)destino; (void)tamanhoEsperado;
    return false;
#endif
}

bool assinaturaAuthenticodeValida(const fs::path& arquivo)
{
#ifdef _WIN32
    WINTRUST_FILE_INFO fileInfo{};
    fileInfo.cbStruct = sizeof(fileInfo);
    fileInfo.pcwszFilePath = arquivo.c_str();
    GUID policy = WINTRUST_ACTION_GENERIC_VERIFY_V2;
    WINTRUST_DATA trust{};
    trust.cbStruct = sizeof(trust);
    trust.dwUIChoice = WTD_UI_NONE;
    trust.fdwRevocationChecks = WTD_REVOKE_WHOLECHAIN;
    trust.dwUnionChoice = WTD_CHOICE_FILE;
    trust.pFile = &fileInfo;
    trust.dwStateAction = WTD_STATEACTION_VERIFY;
    trust.dwProvFlags = WTD_REVOCATION_CHECK_CHAIN_EXCLUDE_ROOT | WTD_CACHE_ONLY_URL_RETRIEVAL;
    const LONG status = WinVerifyTrust(nullptr, &policy, &trust);
    trust.dwStateAction = WTD_STATEACTION_CLOSE;
    WinVerifyTrust(nullptr, &policy, &trust);
    return status == ERROR_SUCCESS;
#else
    (void)arquivo;
    return false;
#endif
}

bool iniciarInstalador(const fs::path& instalador)
{
#ifdef _WIN32
    const std::wstring comando = L"\"" + instalador.wstring() + L"\" /NORESTART";
    std::vector<wchar_t> buffer(comando.begin(), comando.end());
    buffer.push_back(L'\0');
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(instalador.c_str(), buffer.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi))
    {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return true;
    }
    return false;
#else
    (void)instalador;
    return false;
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
    struct SemanticVersion
    {
        std::vector<unsigned long long> core;
        std::vector<std::string> prerelease;
    };
    const auto parse = [](std::string text)
    {
        SemanticVersion version;
        if (!text.empty() && (text.front() == 'v' || text.front() == 'V')) text.erase(0, 1);
        const std::size_t metadata = text.find('+');
        if (metadata != std::string::npos) text.erase(metadata);
        const std::size_t dash = text.find('-');
        std::string prerelease;
        if (dash != std::string::npos)
        {
            prerelease = text.substr(dash + 1);
            text.erase(dash);
        }
        const auto split = [](const std::string& value)
        {
            std::vector<std::string> parts;
            std::size_t start = 0;
            do
            {
                const std::size_t dot = value.find('.', start);
                parts.push_back(value.substr(start, dot == std::string::npos ? dot : dot - start));
                if (dot == std::string::npos) break;
                start = dot + 1;
            } while (true);
            return parts;
        };
        for (const std::string& part : split(text))
        {
            try { version.core.push_back(part.empty() ? 0 : std::stoull(part)); }
            catch (...) { version.core.push_back(0); }
        }
        if (!prerelease.empty()) version.prerelease = split(prerelease);
        return version;
    };
    const SemanticVersion x = parse(a);
    const SemanticVersion y = parse(b);
    const size_t quantidade = std::max(x.core.size(), y.core.size());
    for (size_t i = 0; i < quantidade; ++i)
    {
        const unsigned long long va = i < x.core.size() ? x.core[i] : 0;
        const unsigned long long vb = i < y.core.size() ? y.core[i] : 0;
        if (va < vb) return -1;
        if (va > vb) return 1;
    }
    if (x.prerelease.empty() && y.prerelease.empty()) return 0;
    if (x.prerelease.empty()) return 1;
    if (y.prerelease.empty()) return -1;
    const std::size_t identifiers = std::max(x.prerelease.size(), y.prerelease.size());
    for (std::size_t i = 0; i < identifiers; ++i)
    {
        if (i >= x.prerelease.size()) return -1;
        if (i >= y.prerelease.size()) return 1;
        const std::string& left = x.prerelease[i];
        const std::string& right = y.prerelease[i];
        const bool leftNumeric = !left.empty() && std::all_of(left.begin(), left.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
        const bool rightNumeric = !right.empty() && std::all_of(right.begin(), right.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
        if (leftNumeric && rightNumeric)
        {
            const std::size_t leftStart = left.find_first_not_of('0');
            const std::size_t rightStart = right.find_first_not_of('0');
            const std::string leftValue = leftStart == std::string::npos ? "0" : left.substr(leftStart);
            const std::string rightValue = rightStart == std::string::npos ? "0" : right.substr(rightStart);
            if (leftValue.size() != rightValue.size()) return leftValue.size() < rightValue.size() ? -1 : 1;
            if (leftValue != rightValue) return leftValue < rightValue ? -1 : 1;
        }
        else if (leftNumeric != rightNumeric)
            return leftNumeric ? -1 : 1;
        else if (left != right)
            return left < right ? -1 : 1;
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
    info.buildDisponivel = extrairJsonUnsigned(manifesto, "build");
    const int versionComparison = Updater::compararVersoes(info.versaoAtual, versaoDisponivel);
    if (versionComparison > 0 || (versionComparison == 0 && info.buildDisponivel <= std::stoull(JLS_BUILD)))
        return true; // ja esta na versao do manifesto

#ifndef _WIN32
    info.observacao = "Nova versao " + versaoDisponivel + " publicada. "
        "A instalacao automatica com Authenticode e exclusiva do Windows; "
        "use o instalador da sua plataforma em " JLS_WEBSITE "/releases/latest. "
        "No Termux execute install-termux.sh com --source no checkout atualizado.";
    return true;
#endif

    // Versao mais nova publicada: procura o instalador windows-x64 no manifesto.
    const std::string plataforma = objetoDaPlataforma(manifesto, "windows-x64");
    if (!plataforma.empty())
    {
        info.urlInstalador = extrairJsonString(plataforma, "url");
        info.sha256 = minusculo(extrairJsonString(plataforma, "sha256"));
        info.tamanho = extrairJsonUnsigned(plataforma, "size");
        info.nomeInstalador = extrairJsonString(plataforma, "installer");
        if (info.nomeInstalador.empty())
            info.nomeInstalador = extrairJsonString(plataforma, "name");
    }

    const bool hashValido = info.sha256.size() == 64 &&
        std::all_of(info.sha256.begin(), info.sha256.end(), [](unsigned char c) { return std::isxdigit(c) != 0; });
    const bool nomeValido = !info.nomeInstalador.empty() &&
        fs::path(info.nomeInstalador).filename().string() == info.nomeInstalador &&
        fs::path(info.nomeInstalador).extension() == ".exe";
    if (info.urlInstalador.rfind("https://", 0) != 0 || !hashValido ||
        !nomeValido || info.tamanho == 0)
    {
        return false;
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

    // Fonte explicita e exclusiva para testes/ambientes administrados. Nao
    // mascara manifesto invalido consultando outro servidor inesperadamente.
    if (std::getenv("JLS_UPDATE_MANIFEST") != nullptr)
    {
        info.erro = erro.empty() ? "Manifesto de atualizacao invalido ou incompleto." : erro;
        return info;
    }

    // 2) Fallback: ultima release publicada no GitHub.
    const HttpResultado release = requisitarHttps(
        "https://api.github.com/repos/" JLS_REPOSITORY "/releases/latest", 1024 * 1024);
    if (!release.erro.empty() || release.status != 200)
    {
        if (release.status == 404)
        {
            info.erro = "Canal de atualizacao indisponivel (HTTP 404): repositorio privado, sem acesso ou sem release publicada. "
                "Nao foi possivel confirmar se a sua versao e a mais recente. "
                "O distribuidor deve disponibilizar um manifesto HTTPS acessivel aos testadores.";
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
        JLS_WEBSITE "/releases/download/" + tag + "/release-assets.json";
    std::string manifestoRelease;
    std::string erroRelease;
    if (lerManifesto(urlManifestoRelease, manifestoRelease, erroRelease) &&
        interpretarManifesto(manifestoRelease, info))
    {
        info.ok = true;
        return info;
    }

    info.observacao = "Nova versao " + tag + " publicada. "
        "Instale manualmente em: " JLS_WEBSITE "/releases/tag/" + tag;
    info.ok = true;
    return info;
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
    wchar_t arquivoTemporario[MAX_PATH]{};
    if (GetTempFileNameW(tempBase, L"JLS", 0, arquivoTemporario) == 0)
    {
        TerminalConsole::erro("Nao foi possivel reservar o staging seguro da atualizacao.");
        return false;
    }
    const fs::path instalador(arquivoTemporario);

    std::error_code ec;
    TerminalConsole::info("Baixando instalador oficial...");
    if (!baixarInstalador(info.urlInstalador, instalador, info.tamanho))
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

    TerminalConsole::info("Verificando assinatura Authenticode e cadeia de confianca...");
    if (!assinaturaAuthenticodeValida(instalador))
    {
        fs::remove(instalador, ec);
        TerminalConsole::erro("JL7xx - Atualizacao rejeitada: assinatura Authenticode ausente ou invalida.");
        return false;
    }

    TerminalConsole::sucesso("Instalador verificado: " + info.nomeInstalador);
    TerminalConsole::info("Iniciando a atualizacao completa da JLScript...");
    if (!iniciarInstalador(instalador))
    {
        fs::remove(instalador, ec);
        TerminalConsole::erro("O instalador verificado nao pode ser iniciado.");
        return false;
    }
    TerminalConsole::sucesso("Atualizacao iniciada. Feche e reabra o terminal para usar a nova versao.");
    return true;
#else
    (void)info;
    TerminalConsole::info("Em outras plataformas, baixe a versao mais recente em: " + info.urlInstalador);
    return false;
#endif
}
}
