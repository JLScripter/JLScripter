#include "network/http/client/http_client.hpp"

#include <stdexcept>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <curl/curl.h>
#include <mutex>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define _WININET_
#include <windows.h>
#include <winhttp.h>
#else
#include <cstdio>
#include <cstdlib>
#include <unistd.h>
#endif

namespace
{
    //========================================================
    // Utilitários de conversão e parsing
    //========================================================

    std::string paraMinusculas(std::string s)
    {
        std::transform(s.begin(), s.end(), s.begin(),
                       [](unsigned char c)
                       { return static_cast<char>(std::tolower(c)); });
        return s;
    }

    std::string paraMaisculas(std::string s)
    {
        std::transform(s.begin(), s.end(), s.begin(),
                       [](unsigned char c)
                       { return static_cast<char>(std::toupper(c)); });
        return s;
    }

#ifdef _WIN32
    std::wstring paraWide(const std::string &texto)
    {
        if (texto.empty())
            return std::wstring();
        const int tamanho = MultiByteToWideChar(CP_UTF8, 0, texto.c_str(), -1, nullptr, 0);
        if (tamanho <= 0)
            return std::wstring();
        std::wstring resultado(tamanho - 1, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, texto.c_str(), -1, &resultado[0], tamanho);
        return resultado;
    }

    std::string paraNarrow(const wchar_t *texto)
    {
        if (!texto || !*texto)
            return std::string();
        const int tamanho = WideCharToMultiByte(CP_UTF8, 0, texto, -1, nullptr, 0, nullptr, nullptr);
        if (tamanho <= 0)
            return std::string();
        std::string resultado(tamanho - 1, '\0');
        WideCharToMultiByte(CP_UTF8, 0, texto, -1, &resultado[0], tamanho, nullptr, nullptr);
        return resultado;
    }
#endif

    // Converte a mensagem de erro do SO em texto util.
    std::string mensagemErroSistema(int codigo)
    {
#ifdef _WIN32
        wchar_t buffer[512] = L"";
        FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                       nullptr, static_cast<DWORD>(codigo), 0, buffer, 511, nullptr);
        return paraNarrow(buffer);
#else
        (void)codigo;
        return "erro de sistema";
#endif
    }

    // Adiciona o par (nome, valor) ao mapa de cabecalhos ignorando o case
    // do nome (armazenado em minusculas para consulta simples).
    void adicionarCabecalho(
        std::unordered_map<std::string, std::string> &destino,
        const std::string &nome,
        const std::string &valor)
    {
        std::string chave = paraMinusculas(nome);
        // Remove o nome da primeira linha de status ("HTTP/1.1 200 OK").
        if (chave.rfind("http/", 0) == 0)
            return;
        destino[chave] = valor;
    }

    // Interpreta o texto bruto de cabecalhos ("Nome: valor\r\n...").
    void interpretarCabecalhosBrutos(
        const std::string &brutos,
        std::unordered_map<std::string, std::string> &destino)
    {
        size_t inicio = 0;
        while (inicio < brutos.size())
        {
            size_t fimLinha = brutos.find("\r\n", inicio);
            if (fimLinha == std::string::npos)
            {
                fimLinha = brutos.find('\n', inicio);
                if (fimLinha == std::string::npos)
                    fimLinha = brutos.size();
            }
            std::string linha = brutos.substr(inicio, fimLinha - inicio);
            if (!linha.empty())
            {
                const size_t doisPontos = linha.find(':');
                if (doisPontos != std::string::npos)
                {
                    std::string nome = linha.substr(0, doisPontos);
                    std::string valor = linha.substr(doisPontos + 1);
                    // Remove espacos iniciais do valor.
                    size_t inicioValor = 0;
                    while (inicioValor < valor.size() && (valor[inicioValor] == ' ' || valor[inicioValor] == '\t'))
                        ++inicioValor;
                    adicionarCabecalho(destino, nome, valor.substr(inicioValor));
                }
            }
            if (fimLinha == brutos.size())
                break;
            inicio = fimLinha + (fimLinha < brutos.size() && brutos[fimLinha] == '\r' && fimLinha + 1 < brutos.size() && brutos[fimLinha + 1] == '\n' ? 2 : 1);
        }
    }
} // namespace

//========================================================
// Parsing de URL
//========================================================

bool HttpClient::separarUrl(
    const std::string &url,
    std::string &esquema,
    std::string &host,
    std::string &porta,
    std::string &caminho)
{
    esquema.clear();
    host.clear();
    porta.clear();
    caminho.clear();

    const size_t separador = url.find("://");
    if (separador == std::string::npos)
        return false;

    esquema = paraMinusculas(url.substr(0, separador));
    if (esquema != "http" && esquema != "https")
        return false;

    std::string restante = url.substr(separador + 3);

    // Autoridade: [host][:porta]
    size_t fimAutoridade = restante.find_first_of("/?#");
    std::string autoridade = restante.substr(0, fimAutoridade);

    caminho = (fimAutoridade == std::string::npos) ? "/" : restante.substr(fimAutoridade);
    if (caminho.empty())
        caminho = "/";

    // IPv6 entre colchetes: [::1]:8080
    if (!autoridade.empty() && autoridade[0] == '[')
    {
        const size_t fecha = autoridade.find(']');
        if (fecha == std::string::npos)
            return false;
        host = autoridade.substr(1, fecha - 1);
        if (fecha + 1 < autoridade.size())
        {
            if (autoridade[fecha + 1] != ':')
                return false;
            porta = autoridade.substr(fecha + 2);
        }
    }
    else
    {
        const size_t doisPontos = autoridade.rfind(':');
        if (doisPontos == std::string::npos)
        {
            host = autoridade;
        }
        else
        {
            host = autoridade.substr(0, doisPontos);
            porta = autoridade.substr(doisPontos + 1);
        }
    }

    if (host.empty())
        return false;
    if (porta.empty())
        porta = (esquema == "https") ? "443" : "80";

    return true;
}

//========================================================
// Execução (Windows: WinHTTP)
//========================================================

#ifdef _WIN32
HttpResposta HttpClient::winhttpSolicitar(
    const std::string &metodo,
    const std::string &url,
    const std::vector<std::pair<std::string, std::string>> &cabecalhos,
    const std::string &corpo)
{
    HttpResposta resultado;
    const auto inicio = std::chrono::steady_clock::now();

    // Parsing proprio da URL (evita WinHttpCrackUrl, cuja declaracao no
    // header Wine/MinGW e incompativel entre ANSI e Wide).
    std::string esquema, host, porta, caminho;
    if (!separarUrl(url, esquema, host, porta, caminho))
    {
        resultado.erro = "URL invalida: " + url;
        return resultado;
    }

    const bool seguro = (esquema == "https");
    int portaNumero = 80;
    try
    {
        portaNumero = std::stoi(porta);
    }
    catch (...)
    {
        resultado.erro = "Porta invalida na URL: " + url;
        return resultado;
    }
    if (portaNumero < 1 || portaNumero > 65535)
    {
        resultado.erro = "Porta invalida na URL: " + url;
        return resultado;
    }

    const std::wstring whost = paraWide(host);
    const std::wstring wcaminho = paraWide(caminho);

    HINTERNET sessao = WinHttpOpen(
        L"JLScript/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!sessao)
    {
        resultado.erro = "Falha ao inicializar WinHTTP: " + mensagemErroSistema(GetLastError());
        return resultado;
    }

    HINTERNET conexao = WinHttpConnect(
        sessao, whost.c_str(), static_cast<INTERNET_PORT>(portaNumero), 0);
    if (!conexao)
    {
        resultado.erro = "Falha ao conectar em " + host +
                         ": " + mensagemErroSistema(GetLastError());
        WinHttpCloseHandle(sessao);
        return resultado;
    }

    const std::wstring wmetodo = paraWide(paraMaisculas(metodo));

    HINTERNET requisicao = WinHttpOpenRequest(
        conexao, wmetodo.c_str(), wcaminho.c_str(),
        nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
        seguro ? WINHTTP_FLAG_SECURE : 0);
    if (!requisicao)
    {
        resultado.erro = "Falha ao criar requisicao: " + mensagemErroSistema(GetLastError());
        WinHttpCloseHandle(conexao);
        WinHttpCloseHandle(sessao);
        return resultado;
    }

    // Timeouts: conexao 10s, envio 15s, recebimento 30s.
    DWORD timeoutConexao = 10000, timeoutEnvio = 15000, timeoutRecebimento = 30000;
    WinHttpSetTimeouts(requisicao, 0, timeoutConexao, timeoutEnvio, timeoutRecebimento);

    // Segue redirecionamentos automaticamente (padrao da WinHTTP).
    DWORD politica = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(requisicao, WINHTTP_OPTION_REDIRECT_POLICY, &politica, sizeof(politica));

    // Monta cabecalhos adicionais.
    std::wstring cabecalhosTexto;
    for (const auto &par : cabecalhos)
    {
        if (par.first.empty())
            continue;
        cabecalhosTexto += paraWide(par.first) + L": " + paraWide(par.second) + L"\r\n";
    }

    const LPVOID ponteiroCorpo = corpo.empty() ? WINHTTP_NO_REQUEST_DATA : (LPVOID)corpo.data();
    const DWORD tamanhoCorpo = static_cast<DWORD>(corpo.size());

    const BOOL enviado = WinHttpSendRequest(
        requisicao,
        cabecalhosTexto.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : cabecalhosTexto.c_str(),
        cabecalhosTexto.empty() ? 0 : static_cast<DWORD>(-1L),
        ponteiroCorpo, tamanhoCorpo, tamanhoCorpo, 0);

    if (!enviado)
    {
        resultado.erro = "Falha ao enviar requisicao para " + url +
                         ": " + mensagemErroSistema(GetLastError());
        WinHttpCloseHandle(requisicao);
        WinHttpCloseHandle(conexao);
        WinHttpCloseHandle(sessao);
        return resultado;
    }

    if (!WinHttpReceiveResponse(requisicao, nullptr))
    {
        resultado.erro = "Falha ao receber resposta de " + url +
                         ": " + mensagemErroSistema(GetLastError());
        WinHttpCloseHandle(requisicao);
        WinHttpCloseHandle(conexao);
        WinHttpCloseHandle(sessao);
        return resultado;
    }

    // Status HTTP.
    DWORD codigoStatus = 0;
    DWORD tamanhoStatus = sizeof(codigoStatus);
    if (!WinHttpQueryHeaders(
            requisicao, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &codigoStatus, &tamanhoStatus, WINHTTP_NO_HEADER_INDEX))
    {
        codigoStatus = 0;
    }
    resultado.status = static_cast<int>(codigoStatus);

    // Cabecalhos brutos -> mapa.
    DWORD tamanhoBrutos = 0;
    WinHttpQueryHeaders(
        requisicao, WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX,
        WINHTTP_NO_OUTPUT_BUFFER, &tamanhoBrutos, WINHTTP_NO_HEADER_INDEX);
    if (tamanhoBrutos > 0)
    {
        std::wstring brutosWide(tamanhoBrutos / sizeof(wchar_t), L'\0');
        if (WinHttpQueryHeaders(
                requisicao, WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX,
                &brutosWide[0], &tamanhoBrutos, WINHTTP_NO_HEADER_INDEX))
        {
            interpretarCabecalhosBrutos(paraNarrow(brutosWide.c_str()), resultado.cabecalhos);
        }
    }

    // Corpo.
    DWORD disponivel = 0;
    do
    {
        if (!WinHttpQueryDataAvailable(requisicao, &disponivel))
            break;
        if (disponivel == 0)
            break;
        std::string trecho(disponivel, '\0');
        DWORD lidos = 0;
        if (!WinHttpReadData(requisicao, &trecho[0], disponivel, &lidos))
            break;
        if (lidos == 0)
            break;
        resultado.corpo.append(trecho.data(), lidos);
    } while (true);

    WinHttpCloseHandle(requisicao);
    WinHttpCloseHandle(conexao);
    WinHttpCloseHandle(sessao);

    resultado.tempoMs = static_cast<long long>(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - inicio)
            .count());

    return resultado;
}
#endif // _WIN32

//========================================================
// Execução (outras plataformas: curl via subprocesso)
//========================================================

#ifndef _WIN32
namespace
{
    std::string citar(const std::string &valor)
    {
        std::string citado = "\"";
        for (char c : valor)
        {
            if (c == '"' || c == '\\' || c == '$' || c == '`')
                citado += '\\';
            citado += c;
        }
        citado += '"';
        return citado;
    }

    HttpResposta curlSolicitar(
        const std::string &metodo,
        const std::string &url,
        const std::vector<std::pair<std::string, std::string>> &cabecalhos,
        const std::string &corpo)
    {
        HttpResposta resultado;
        const auto inicio = std::chrono::steady_clock::now();

        const char *tmpdir = std::getenv("TMPDIR");
        const std::string base = (tmpdir && *tmpdir) ? tmpdir : "/tmp";
        const std::string prefixo = base + "/jls_curl_" + std::to_string(getpid());

        const std::string arquivoSaida = prefixo + "_saida.tmp";
        const std::string arquivoCorpo = prefixo + "_corpo.tmp";
        const std::string arquivoCabecalhos = prefixo + "_cabecalhos.tmp";

        std::string comando = "curl -sS -L -m 30 -X " + paraMaisculas(metodo);

        for (const auto &par : cabecalhos)
        {
            if (par.first.empty())
                continue;
            comando += " -H " + citar(par.first + ": " + par.second);
        }

        if (!corpo.empty())
        {
            FILE *arquivo = std::fopen(arquivoCorpo.c_str(), "wb");
            if (arquivo)
            {
                std::fwrite(corpo.data(), 1, corpo.size(), arquivo);
                std::fclose(arquivo);
                comando += " --data-binary @" + citar(arquivoCorpo);
            }
        }

        comando += " -o " + citar(arquivoSaida) +
                   " -D " + citar(arquivoCabecalhos) +
                   " -w \"\\n%{http_code}\" " + citar(url);

        FILE *pipe = popen(comando.c_str(), "r");
        if (!pipe)
        {
            resultado.erro = "curl nao esta disponivel. Instale curl para usar o cliente HTTP nesta plataforma.";
            return resultado;
        }

        std::string saida;
        char buffer[4096];
        size_t lidos = 0;
        while ((lidos = fread(buffer, 1, sizeof(buffer), pipe)) > 0)
            saida.append(buffer, lidos);
        pclose(pipe);

        // Ultima linha = status code.
        const size_t quebra = saida.find_last_of('\n');
        const std::string ultimaLinha = (quebra == std::string::npos)
                                            ? saida
                                            : saida.substr(quebra + 1);
        try
        {
            resultado.status = std::stoi(ultimaLinha);
        }
        catch (...)
        {
            resultado.erro = "curl falhou: " + (ultimaLinha.empty() ? "sem resposta" : ultimaLinha);
            return resultado;
        }

        // Cabecalhos registrados no arquivo -D.
        FILE *arquivoCabecalhosAberto = std::fopen(arquivoCabecalhos.c_str(), "rb");
        if (arquivoCabecalhosAberto)
        {
            std::string brutos;
            char chunk[4096];
            size_t n = 0;
            while ((n = fread(chunk, 1, sizeof(chunk), arquivoCabecalhosAberto)) > 0)
                brutos.append(chunk, n);
            std::fclose(arquivoCabecalhosAberto);
            interpretarCabecalhosBrutos(brutos, resultado.cabecalhos);
        }

        // Corpo gravado no arquivo -o.
        FILE *arquivoSaidaAberto = std::fopen(arquivoSaida.c_str(), "rb");
        if (arquivoSaidaAberto)
        {
            char chunk[8192];
            size_t n = 0;
            while ((n = fread(chunk, 1, sizeof(chunk), arquivoSaidaAberto)) > 0)
                resultado.corpo.append(chunk, n);
            std::fclose(arquivoSaidaAberto);
        }

        std::remove(arquivoSaida.c_str());
        std::remove(arquivoCorpo.c_str());
        std::remove(arquivoCabecalhos.c_str());

        resultado.tempoMs = static_cast<long long>(
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - inicio)
                .count());

        return resultado;
    }
} // namespace
#endif // !_WIN32

//========================================================
// API pública
//========================================================

HttpResposta HttpClient::solicitar(
    const std::string &metodo,
    const std::string &url,
    const std::vector<std::pair<std::string, std::string>> &cabecalhos,
    const std::string &corpo)
{
    std::string esquema, host, porta, caminho;
    if (!separarUrl(url, esquema, host, porta, caminho))
    {
        HttpResposta invalida;
        invalida.erro = "URL invalida: use http:// ou https:// (ex.: https://exemplo.com/caminho). Recebida: " + url;
        return invalida;
    }

#ifdef _WIN32
    return winhttpSolicitar(metodo, url, cabecalhos, corpo);
#else
    return curlSolicitar(metodo, url, cabecalhos, corpo);
#endif
}

HttpResposta HttpClient::obter(const std::string &url)
{
    return solicitar("GET", url);
}

HttpResposta HttpClient::obter(const std::string& url, std::size_t limit)
{
    HttpResposta result;
    if (!limit || url.rfind("https://", 0) != 0) {
        result.erro = "Download de pacote exige HTTPS e limite positivo.";
        return result;
    }
    static std::once_flag init;
    std::call_once(init, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });
    CURL* handle = curl_easy_init();
    if (!handle) { result.erro = "Nao foi possivel criar cliente HTTPS."; return result; }
    struct Body { std::string* text; std::size_t max; bool exceeded=false; } body{&result.corpo,limit};
    curl_easy_setopt(handle,CURLOPT_URL,url.c_str());
    curl_easy_setopt(handle,CURLOPT_FOLLOWLOCATION,1L);
    curl_easy_setopt(handle,CURLOPT_MAXREDIRS,5L);
    curl_easy_setopt(handle,CURLOPT_PROTOCOLS_STR,"https");
    curl_easy_setopt(handle,CURLOPT_REDIR_PROTOCOLS_STR,"https");
    curl_easy_setopt(handle,CURLOPT_CONNECTTIMEOUT,10L);
    curl_easy_setopt(handle,CURLOPT_TIMEOUT,120L);
    curl_easy_setopt(handle,CURLOPT_SSL_VERIFYPEER,1L);
    curl_easy_setopt(handle,CURLOPT_SSL_VERIFYHOST,2L);
#ifdef _WIN32
    // Installed Windows runtimes use the OS trust store, not an MSYS2 CA path.
    curl_easy_setopt(handle,CURLOPT_SSL_OPTIONS,static_cast<long>(CURLSSLOPT_NATIVE_CA));
    curl_easy_setopt(handle,CURLOPT_CAINFO,static_cast<const char*>(nullptr));
    curl_easy_setopt(handle,CURLOPT_CAPATH,static_cast<const char*>(nullptr));
#endif
    curl_easy_setopt(handle,CURLOPT_MAXFILESIZE_LARGE,static_cast<curl_off_t>(limit));
    curl_easy_setopt(handle,CURLOPT_USERAGENT,"JLScript-PackageManager");
    curl_easy_setopt(handle,CURLOPT_WRITEDATA,&body);
    curl_easy_setopt(handle,CURLOPT_WRITEFUNCTION,+[](char* data,std::size_t size,std::size_t count,void* context)->std::size_t {
        auto& target=*static_cast<Body*>(context);
        if(size && count>target.max/size){target.exceeded=true;return 0;}
        const auto bytes=size*count;
        if(bytes>target.max-target.text->size()){target.exceeded=true;return 0;}
        try {target.text->append(data,bytes);return bytes;}catch(...){return 0;}
    });
    const auto status=curl_easy_perform(handle);
    long code=0;curl_easy_getinfo(handle,CURLINFO_RESPONSE_CODE,&code);result.status=static_cast<int>(code);
    if(status!=CURLE_OK)result.erro=body.exceeded?"Resposta HTTPS excedeu o limite.":curl_easy_strerror(status);
    curl_easy_cleanup(handle);
    return result;
}

HttpResposta HttpClient::enviarJson(const std::string &url, const std::string &corpo)
{
    return solicitar("POST", url,
                     {{"Content-Type", "application/json; charset=utf-8"}},
                     corpo);
}

HttpResposta HttpClient::enviar(const std::string &url, const std::string &corpo)
{
    return solicitar("POST", url, {}, corpo);
}
