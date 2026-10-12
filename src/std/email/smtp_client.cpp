#include "std/email/smtp_client.hpp"

#include "std/common/module_utils.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"

#include <curl/curl.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <initializer_list>
#include <memory>
#include <stdexcept>
#include <vector>

namespace
{
std::string exigirTexto(Object *objeto, const std::string &campo, const std::string &contexto)
{
    if (!objeto || !objeto->existe(campo)) throw std::runtime_error("ArgumentError: " + contexto + " exige '" + campo + "'.");
    Value valor = objeto->obter(campo);
    if (valor.tipo != ValueType::STRING || valor.texto.empty()) throw std::runtime_error("ArgumentError: '" + campo + "' deve ser texto não vazio.");
    return valor.texto;
}

std::string textoOpcional(Object *objeto, const std::string &campo)
{
    if (!objeto || !objeto->existe(campo)) return {};
    Value valor = objeto->obter(campo);
    if (valor.tipo != ValueType::STRING) throw std::runtime_error("ArgumentError: '" + campo + "' deve ser texto.");
    return valor.texto;
}

const char *primeiroCampo(Object *objeto, std::initializer_list<const char *> campos)
{
    if (!objeto) return nullptr;
    for (const char *campo : campos)
    {
        if (objeto->existe(campo)) return campo;
    }
    return nullptr;
}

std::string exigirTexto(Object *objeto, std::initializer_list<const char *> campos,
                        const std::string &campoCanonico, const std::string &contexto)
{
    const char *campo = primeiroCampo(objeto, campos);
    if (!campo) throw std::runtime_error("ArgumentError: " + contexto + " exige '" + campoCanonico + "'.");
    return exigirTexto(objeto, campo, contexto);
}

std::string textoOpcional(Object *objeto, std::initializer_list<const char *> campos)
{
    const char *campo = primeiroCampo(objeto, campos);
    return campo ? textoOpcional(objeto, campo) : std::string{};
}

void bloquearCabecalho(const std::string &valor, const std::string &campo)
{
    if (valor.find('\r') != std::string::npos || valor.find('\n') != std::string::npos)
        throw std::runtime_error("#email bloqueou quebra de linha no campo '" + campo + "'.");
}

struct CurlDeleter { void operator()(CURL *curl) const { if (curl) curl_easy_cleanup(curl); } };
struct MimeDeleter { void operator()(curl_mime *mime) const { if (mime) curl_mime_free(mime); } };
struct SlistDeleter { void operator()(curl_slist *lista) const { if (lista) curl_slist_free_all(lista); } };

const char *tipoMime(const std::filesystem::path &arquivo)
{
    std::string extensao = arquivo.extension().string();
    std::transform(extensao.begin(), extensao.end(), extensao.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (extensao == ".png") return "image/png";
    if (extensao == ".jpg" || extensao == ".jpeg") return "image/jpeg";
    if (extensao == ".gif") return "image/gif";
    if (extensao == ".pdf") return "application/pdf";
    if (extensao == ".csv") return "text/csv; charset=utf-8";
    if (extensao == ".txt") return "text/plain; charset=utf-8";
    return "application/octet-stream";
}
}

SmtpClient::SmtpClient(Object *configuracao) : NativeObject("email.smtp")
{
    static const CURLcode inicio = curl_global_init(CURL_GLOBAL_DEFAULT);
    if (inicio != CURLE_OK) throw std::runtime_error("#email não conseguiu iniciar o transporte TLS/SMTP.");
    host = exigirTexto(configuracao, "host", "email.smtp");
    if (const char *campoPorta = primeiroCampo(configuracao, {"porta", "port"}))
    {
        Value valor = configuracao->obter(campoPorta);
        if (valor.tipo != ValueType::NUMBER || valor.numero < 1 || valor.numero > 65535 || valor.numero != static_cast<int>(valor.numero))
            throw std::runtime_error("ArgumentError: porta SMTP inválida.");
        porta = static_cast<int>(valor.numero);
    }
    usuario = textoOpcional(configuracao, {"usuario", "username"});
    senha = textoOpcional(configuracao, {"senha", "password"});
    remetente = textoOpcional(configuracao, {"de", "from"});
    if (remetente.empty()) remetente = usuario;
    if (configuracao->existe("tls"))
    {
        Value valor = configuracao->obter("tls");
        if (valor.tipo != ValueType::BOOLEAN) throw std::runtime_error("ArgumentError: email.smtp.tls deve ser booleano.");
        tls = valor.booleano;
    }
    if (!tls && host != "127.0.0.1" && host != "localhost" && host != "::1")
        throw std::runtime_error("#email só permite SMTP sem TLS em loopback para testes locais.");
    if (remetente.empty()) throw std::runtime_error("ArgumentError: email.smtp exige 'de' ou 'usuario' como remetente.");
    bloquearCabecalho(remetente, "de");
}

bool SmtpClient::possuiMetodo(const std::string &nome) const { return nome == "enviar" || nome == "send"; }

Value SmtpClient::enviar(Object *mensagem)
{
    const std::string destinatario = exigirTexto(mensagem, {"para", "to"}, "para/to", "email.smtp.enviar");
    const std::string assunto = exigirTexto(mensagem, {"assunto", "subject"}, "assunto/subject", "email.smtp.enviar");
    const std::string texto = textoOpcional(mensagem, {"texto", "text"});
    const std::string html = textoOpcional(mensagem, "html");
    if (texto.empty() && html.empty()) throw std::runtime_error("ArgumentError: email.smtp.enviar exige 'texto' ou 'html'.");
    bloquearCabecalho(destinatario, "para"); bloquearCabecalho(assunto, "assunto");

    std::unique_ptr<CURL, CurlDeleter> curl(curl_easy_init());
    if (!curl) throw std::runtime_error("#email não conseguiu criar sessão SMTP.");
    const std::string url = "smtp://" + host + ":" + std::to_string(porta);
    curl_easy_setopt(curl.get(), CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl.get(), CURLOPT_MAIL_FROM, remetente.c_str());
    curl_easy_setopt(curl.get(), CURLOPT_USERNAME, usuario.empty() ? nullptr : usuario.c_str());
    curl_easy_setopt(curl.get(), CURLOPT_PASSWORD, senha.empty() ? nullptr : senha.c_str());
    curl_easy_setopt(curl.get(), CURLOPT_USE_SSL, tls ? CURLUSESSL_ALL : CURLUSESSL_NONE);
    curl_easy_setopt(curl.get(), CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl.get(), CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(curl.get(), CURLOPT_CONNECTTIMEOUT_MS, 5000L);
    curl_easy_setopt(curl.get(), CURLOPT_TIMEOUT_MS, 15000L);

    curl_slist *destinosRaw = nullptr;
    destinosRaw = curl_slist_append(destinosRaw, destinatario.c_str());
    std::unique_ptr<curl_slist, SlistDeleter> destinos(destinosRaw);
    curl_easy_setopt(curl.get(), CURLOPT_MAIL_RCPT, destinos.get());

    curl_slist *cabecalhosRaw = nullptr;
    cabecalhosRaw = curl_slist_append(cabecalhosRaw, ("To: " + destinatario).c_str());
    cabecalhosRaw = curl_slist_append(cabecalhosRaw, ("From: " + remetente).c_str());
    cabecalhosRaw = curl_slist_append(cabecalhosRaw, ("Subject: " + assunto).c_str());
    std::unique_ptr<curl_slist, SlistDeleter> cabecalhos(cabecalhosRaw);
    curl_easy_setopt(curl.get(), CURLOPT_HTTPHEADER, cabecalhos.get());

    std::unique_ptr<curl_mime, MimeDeleter> mime(curl_mime_init(curl.get()));
    auto adicionarCorpo = [&](const std::string &conteudo, const char *tipo) {
        curl_mimepart *parte = curl_mime_addpart(mime.get());
        curl_mime_data(parte, conteudo.data(), conteudo.size());
        curl_mime_type(parte, tipo);
    };
    if (!texto.empty()) adicionarCorpo(texto, "text/plain; charset=utf-8");
    if (!html.empty()) adicionarCorpo(html, "text/html; charset=utf-8");
    if (const char *campoAnexos = primeiroCampo(mensagem, {"anexos", "attachments"}))
    {
        Value anexos = mensagem->obter(campoAnexos);
        if (anexos.tipo != ValueType::LISTA || !anexos.lista) throw std::runtime_error("ArgumentError: anexos deve ser lista.");
        for (const auto &anexo : anexos.lista->valores)
        {
            if (anexo.tipo != ValueType::STRING || !std::filesystem::is_regular_file(anexo.texto))
                throw std::runtime_error("#email: anexo não encontrado: " + anexo.toString());
            curl_mimepart *parte = curl_mime_addpart(mime.get());
            curl_mime_filedata(parte, anexo.texto.c_str());
            curl_mime_filename(parte, std::filesystem::path(anexo.texto).filename().string().c_str());
            curl_mime_type(parte, tipoMime(anexo.texto));
            curl_mime_encoder(parte, "base64");
        }
    }
    curl_easy_setopt(curl.get(), CURLOPT_MIMEPOST, mime.get());
    const CURLcode codigo = curl_easy_perform(curl.get());
    if (codigo != CURLE_OK) throw std::runtime_error("#email.smtp.enviar falhou: " + std::string(curl_easy_strerror(codigo)));
    return Value::fromBoolean(true);
}

Value SmtpClient::executarMetodo(const std::string &nome, const std::vector<Value> &argumentos)
{
    if (nome == "enviar" || nome == "send")
    {
        ModuleUtils::quantidade(argumentos, 1, 1, "email.smtp.enviar");
        if (argumentos[0].tipo != ValueType::OBJECT || !argumentos[0].objeto)
            throw std::runtime_error("ArgumentError: email.smtp.enviar exige objeto de mensagem.");
        return enviar(argumentos[0].objeto);
    }
    return NativeObject::executarMetodo(nome, argumentos);
}
