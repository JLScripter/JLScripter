#include "std/email/smtp_client.hpp"
#include "runtime/files/file_service.hpp"
#include "runtime/text/utf8.hpp"
#include "runtime/time/time_runtime.hpp"
#include "std/common/module_utils.hpp"
#include <algorithm>
#include <cmath>
#include <curl/curl.h>
#include <filesystem>
#include <memory>
#include <set>
namespace {
[[noreturn]] void fail(const std::string &message) {
  throw JLRuntimeError(JLErrorCode::ARGUMENT, "SmtpError: " + message,
                       "email.smtp", {}, {}, {}, {},
                       "Confira endereco, TLS, autenticacao e disponibilidade "
                       "do servidor; credenciais nao sao exibidas.");
}
Value field(Object *object, std::initializer_list<const char *> names,
            Value fallback = Value{}) {
  bool found = false;
  Value result = fallback;
  for (auto name : names)
    if (object && object->existe(name)) {
      if (found)
        fail("aliases de campo duplicados.");
      found = true;
      result = object->obter(name);
    }
  return result;
}
std::string text(const Value &value, bool required = false) {
  if (value.tipo == ValueType::NULL_VALUE && !required)
    return "";
  if (value.tipo != ValueType::STRING || (required && value.texto.empty()) ||
      value.texto.size() > 8U * 1024 * 1024 ||
      value.texto.find('\0') != std::string::npos ||
      !jls::utf8::valid(value.texto))
    fail("campo de texto invalido, excessivo ou com NUL.");
  return value.texto;
}
void header(const std::string &value) {
  if (value.size() > 4096 ||
      std::any_of(value.begin(), value.end(),
                  [](unsigned char c) { return c < 32 || c == 127; }))
    fail("caractere de controle ou tamanho invalido em cabecalho.");
}
std::string address(const Value &value) {
  auto result = text(value, true);
  header(result);
  if (result.size() > 254)
    fail("endereco excessivo.");
  const auto at = result.find('@');
  if (at == std::string::npos || at == 0 || at > 64 ||
      at + 1 == result.size() || result.find('@', at + 1) != std::string::npos)
    fail("endereco de email invalido.");
  const auto local = result.substr(0, at), domain = result.substr(at + 1);
  if (local.front() == '.' || local.back() == '.' ||
      local.find("..") != std::string::npos)
    fail("parte local do endereco invalida.");
  for (unsigned char c : local)
    if (!(std::isalnum(c) ||
          std::string(".!#$%&'*+-/=?^_`{|}~").find(c) != std::string::npos) ||
        c >= 128)
      fail("email exige endereco ASCII sem nome de exibicao.");
  std::size_t start = 0;
  for (std::size_t i = 0; i <= domain.size(); ++i)
    if (i == domain.size() || domain[i] == '.') {
      if (i == start || i - start > 63 || domain[start] == '-' ||
          domain[i - 1] == '-')
        fail("dominio de email invalido.");
      for (auto p = start; p < i; ++p) {
        auto c = static_cast<unsigned char>(domain[p]);
        if (c >= 128 || !(std::isalnum(c) || c == '-'))
          fail("dominio de email invalido.");
      }
      start = i + 1;
    }
  return result;
}
std::vector<std::string> addresses(const Value &value, bool required = false) {
  if (value.tipo == ValueType::NULL_VALUE && !required)
    return {};
  std::vector<std::string> result;
  if (value.tipo == ValueType::STRING)
    result.push_back(address(value));
  else if (value.tipo == ValueType::LISTA && value.lista) {
    if (value.lista->valores.size() > 100)
      fail("maximo de 100 destinatarios por campo.");
    for (const auto &item : value.lista->valores)
      result.push_back(address(item));
  } else
    fail("destinatarios exigem endereco ou lista.");
  if (required && result.empty())
    fail("lista de destinatarios vazia.");
  return result;
}
std::string join(const std::vector<std::string> &list) {
  std::string result;
  for (const auto &value : list) {
    if (!result.empty())
      result += ", ";
    result += value;
  }
  return result;
}
std::string subject(const std::string &value) {
  header(value);
  if (value.size() <= 150 &&
      std::all_of(value.begin(), value.end(),
                  [](unsigned char c) { return c < 128; }))
    return value;
  std::string result;
  for (std::size_t start = 0; start < value.size();) {
    auto end = std::min(start + 42, value.size());
    while (end < value.size() &&
           (static_cast<unsigned char>(value[end]) & 0xc0) == 0x80)
      --end;
    std::vector<std::uint8_t> bytes(value.begin() + start, value.begin() + end);
    if (!result.empty())
      result += "\r\n ";
    result +=
        "=?UTF-8?B?" +
        ByteBuffer(std::move(bytes)).executarMetodo("toBase64", {}).texto +
        "?=";
    start = end;
  }
  return result;
}
struct CurlDelete {
  void operator()(CURL *c) const {
    if (c)
      curl_easy_cleanup(c);
  }
};
struct MimeDelete {
  void operator()(curl_mime *m) const {
    if (m)
      curl_mime_free(m);
  }
};
struct ListDelete {
  void operator()(curl_slist *p) const {
    if (p)
      curl_slist_free_all(p);
  }
};
using Mime = std::unique_ptr<curl_mime, MimeDelete>;
using HeaderList = std::unique_ptr<curl_slist, ListDelete>;
void checked(CURLcode code) {
  if (code != CURLE_OK)
    fail("falha ao configurar transporte/MIME (codigo " + std::to_string(code) +
         ").");
}
void append(HeaderList &list, const std::string &value) {
  auto *next = curl_slist_append(list.get(), value.c_str());
  if (!next)
    fail("memoria insuficiente ao preparar cabecalhos.");
  list.release();
  list.reset(next);
}
template <class T> void set(CURL *curl, CURLoption option, T value) {
  checked(curl_easy_setopt(curl, option, value));
}
curl_mimepart *part(curl_mime *mime) {
  auto *result = curl_mime_addpart(mime);
  if (!result)
    fail("memoria insuficiente ao preparar MIME.");
  return result;
}
const char *mimeType(const std::filesystem::path &path) {
  auto ext = path.extension().u8string();
  for (auto &c : ext)
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  if (ext == ".png")
    return "image/png";
  if (ext == ".jpg" || ext == ".jpeg")
    return "image/jpeg";
  if (ext == ".pdf")
    return "application/pdf";
  if (ext == ".txt")
    return "text/plain; charset=utf-8";
  if (ext == ".csv")
    return "text/csv; charset=utf-8";
  return "application/octet-stream";
}
long timeout(Object *config, std::initializer_list<const char *> names,
             long initial) {
  const auto value = field(config, names);
  if (value.tipo == ValueType::NULL_VALUE)
    return initial;
  const auto result = TimeRuntime::extrairDuracao(value, "email.timeout");
  if (result < 1 || result > 120000 ||
      (value.tipo == ValueType::NUMBER &&
       std::floor(value.numero) != value.numero))
    fail("timeout deve ser inteiro 1..120000 ms.");
  return static_cast<long>(result);
}
} // namespace
SmtpClient::SmtpClient(Object *config) : NativeObject("email.smtp") {
  static const auto initialized = curl_global_init(CURL_GLOBAL_DEFAULT);
  if (initialized != CURLE_OK)
    fail("transporte indisponivel.");
  host = text(field(config, {"host"}), true);
  if (host.size() > 253 ||
      host.find_first_of("/@?#\\ \t\r\n") != std::string::npos)
    fail("host SMTP invalido.");
  for (unsigned char c : host)
    if (!(std::isalnum(c) || c == '.' || c == '-' || c == ':') || c >= 128)
      fail("host SMTP invalido.");
  const auto port = field(config, {"porta", "port"}, Value::fromNumber(587));
  if (port.tipo != ValueType::NUMBER || !std::isfinite(port.numero) ||
      port.numero < 1 || port.numero > 65535 ||
      std::floor(port.numero) != port.numero)
    fail("porta SMTP invalida.");
  porta = static_cast<int>(port.numero);
  usuario = text(field(config, {"usuario", "username"}));
  senha = text(field(config, {"senha", "password"}));
  if (usuario.size() > 8192 || senha.size() > 8192)
    fail("credencial excessiva.");
  auto sender = field(config, {"de", "from"});
  if (sender.tipo == ValueType::NULL_VALUE)
    sender = Value::fromString(usuario);
  remetente = address(sender);
  const auto useTLS = field(config, {"tls"}, Value::fromBoolean(true));
  if (useTLS.tipo != ValueType::BOOLEAN)
    fail("tls deve ser booleano.");
  tls = useTLS.booleano;
  if (!tls && host != "127.0.0.1" && host != "localhost" && host != "::1")
    fail("SMTP sem TLS permitido apenas em loopback.");
  timeoutMs = timeout(config, {"timeout", "tempoLimite"}, 15000);
  connectTimeoutMs = timeout(config, {"connectTimeout", "tempoConexao"}, 5000);
}
bool SmtpClient::possuiMetodo(const std::string &name) const {
  return name == "enviar" || name == "send";
}
Value SmtpClient::enviar(Object *message) {
  const auto to = addresses(field(message, {"para", "to"}), true),
             cc = addresses(field(message, {"cc"})),
             bcc = addresses(field(message, {"bcc", "cco"}));
  const auto title =
      subject(text(field(message, {"assunto", "subject"}), true));
  const auto plain = text(field(message, {"texto", "text"})),
             html = text(field(message, {"html"}));
  if (plain.empty() && html.empty())
    fail("informe texto ou HTML.");
  std::unique_ptr<CURL, CurlDelete> curl(curl_easy_init());
  if (!curl)
    fail("nao foi possivel criar sessao.");
  auto server = host;
  if (!tls && server == "localhost")
    server = "127.0.0.1";
  if (server.find(':') != std::string::npos)
    server = "[" + server + "]";
  const auto url = "smtp://" + server + ":" + std::to_string(porta);
  set(curl.get(), CURLOPT_URL, url.c_str());
  set(curl.get(), CURLOPT_MAIL_FROM, remetente.c_str());
  set(curl.get(), CURLOPT_USERNAME,
      usuario.empty() ? nullptr : usuario.c_str());
  set(curl.get(), CURLOPT_PASSWORD, senha.empty() ? nullptr : senha.c_str());
  set(curl.get(), CURLOPT_USE_SSL, tls ? CURLUSESSL_ALL : CURLUSESSL_NONE);
  set(curl.get(), CURLOPT_SSL_VERIFYPEER, 1L);
  set(curl.get(), CURLOPT_SSL_VERIFYHOST, 2L);
  set(curl.get(), CURLOPT_CONNECTTIMEOUT_MS, connectTimeoutMs);
  set(curl.get(), CURLOPT_TIMEOUT_MS, timeoutMs);
  set(curl.get(), CURLOPT_NOSIGNAL, 1L);
  if (!tls)
    set(curl.get(), CURLOPT_PROXY, "");
  HeaderList recipients, headers;
  std::set<std::string> unique;
  for (const auto *list : {&to, &cc, &bcc})
    for (const auto &item : *list)
      if (unique.insert(item).second)
        append(recipients, item);
  if (unique.size() > 100)
    fail("maximo total de 100 destinatarios.");
  set(curl.get(), CURLOPT_MAIL_RCPT, recipients.get());
  append(headers, "To: " + join(to));
  append(headers, "From: " + remetente);
  append(headers, "Subject: " + title);
  if (!cc.empty())
    append(headers, "Cc: " + join(cc));
  set(curl.get(), CURLOPT_HTTPHEADER, headers.get());
  Mime mime(curl_mime_init(curl.get()));
  if (!mime)
    fail("memoria insuficiente para MIME.");
  auto body = [&](curl_mime *container, const std::string &data,
                  const char *type) {
    auto *item = part(container);
    checked(curl_mime_data(item, data.data(), data.size()));
    checked(curl_mime_type(item, type));
    checked(curl_mime_encoder(item, "base64"));
  };
  if (!plain.empty() && !html.empty()) {
    Mime alternatives(curl_mime_init(curl.get()));
    if (!alternatives)
      fail("memoria insuficiente para MIME.");
    body(alternatives.get(), plain, "text/plain; charset=utf-8");
    body(alternatives.get(), html, "text/html; charset=utf-8");
    auto *item = part(mime.get());
    checked(curl_mime_subparts(item, alternatives.get()));
    alternatives.release();
    checked(curl_mime_type(item, "multipart/alternative"));
  } else if (!plain.empty())
    body(mime.get(), plain, "text/plain; charset=utf-8");
  else
    body(mime.get(), html, "text/html; charset=utf-8");
  const auto files = field(message, {"anexos", "attachments"});
  std::size_t total = plain.size() + html.size();
  if (files.tipo != ValueType::NULL_VALUE) {
    if (files.tipo != ValueType::LISTA || !files.lista ||
        files.lista->valores.size() > 32)
      fail("anexos exigem lista de ate 32 arquivos.");
    for (const auto &file : files.lista->valores) {
      const auto pathText = text(file, true);
      const auto path = jls::files::FileService::local().path(pathText);
      const auto filename = path.filename().u8string();
      header(filename);
      const auto bytes =
          jls::files::FileService::local().readRaw(pathText, 16U * 1024 * 1024);
      if (bytes.size() > 32U * 1024 * 1024 - total)
        fail("mensagem excede 32 MiB.");
      total += bytes.size();
      auto *item = part(mime.get());
      checked(curl_mime_data(item, bytes.data(), bytes.size()));
      checked(curl_mime_filename(item, filename.c_str()));
      checked(curl_mime_type(item, mimeType(path)));
      checked(curl_mime_encoder(item, "base64"));
    }
  }
  set(curl.get(), CURLOPT_MIMEPOST, mime.get());
  const auto status = curl_easy_perform(curl.get());
  if (status != CURLE_OK) {
    long response = 0;
    curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &response);
    fail(std::string(status == CURLE_OPERATION_TIMEDOUT ? "SmtpTimeoutError"
                     : status == CURLE_LOGIN_DENIED ? "SmtpAuthenticationError"
                                                    : "SmtpTransportError") +
         ": curl=" + std::to_string(status) +
         ", SMTP=" + std::to_string(response) + ".");
  }
  return Value::fromBoolean(true);
}
Value SmtpClient::executarMetodo(const std::string &name,
                                 const std::vector<Value> &args) {
  if (name == "send" || name == "enviar") {
    ModuleUtils::quantidade(args, 1, 1, "email.smtp.send");
    if (args[0].tipo != ValueType::OBJECT || !args[0].objeto)
      fail("mensagem deve ser objeto.");
    return enviar(args[0].objeto);
  }
  return NativeObject::executarMetodo(name, args);
}
