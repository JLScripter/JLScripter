#include "std/crypto/password_hash.hpp"
#include "std/common/module_utils.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <memory>
#include <openssl/core_names.h>
#include <openssl/crypto.h>
#include <openssl/err.h>
#include <openssl/kdf.h>
#include <openssl/params.h>
#include <openssl/rand.h>

namespace jls::password {
namespace {
constexpr std::size_t maxPassword = 1024 * 1024;
[[noreturn]] void error(const std::string &message) {
  throw JLRuntimeError(JLErrorCode::ARGUMENT, "PasswordHashError: " + message,
                       "crypto.password");
}
void checkPassword(const std::string &password) {
  if (password.size() > maxPassword)
    error("senha excede o limite de 1 MiB.");
}
using Salt = std::array<unsigned char, 16>;
struct Secret {
  std::array<unsigned char, 32> data{};
  ~Secret() { OPENSSL_cleanse(data.data(), data.size()); }
};
struct Cost {
  std::string algorithm = "argon2id";
  unsigned memory = 65536, iterations = 3, parallelism = 1;
};
void validate(const Cost &cost) {
  if (cost.algorithm == "argon2id") {
    if (cost.memory < 19456 || cost.memory > 131072 || cost.iterations < 2 ||
        cost.iterations > 6 || cost.parallelism < 1 || cost.parallelism > 4)
      error("custos Argon2id fora dos limites: memoryKiB 19456..131072, "
            "iterations 2..6, parallelism 1..4.");
  } else if (cost.algorithm == "scrypt") {
    // N=2^17, r=8, p=1; fixed bounded fallback for older OpenSSL providers.
    if (cost.memory != 131072 || cost.iterations != 8 || cost.parallelism != 1)
      error("parametros scrypt invalidos.");
  } else
    error("algoritmo de senha desconhecido.");
}
bool argonAvailable() {
  EVP_KDF *kdf = EVP_KDF_fetch(nullptr, "ARGON2ID", nullptr);
  if (kdf) {
    EVP_KDF_free(kdf);
    return true;
  }
  ERR_clear_error();
  return false;
}
void derive(const std::string &password, const Salt &salt, const Cost &cost,
            Secret &result) {
  checkPassword(password);
  validate(cost);
  if (cost.algorithm == "scrypt") {
    if (EVP_PBE_scrypt(password.data(), password.size(), salt.data(),
                       salt.size(), 131072, 8, 1, 160ULL * 1024 * 1024,
                       result.data.data(), result.data.size()) != 1)
      error("nao foi possivel derivar a senha com scrypt.");
    return;
  }
  std::unique_ptr<EVP_KDF, decltype(&EVP_KDF_free)> kdf(
      EVP_KDF_fetch(nullptr, "ARGON2ID", nullptr), EVP_KDF_free);
  if (!kdf) {
    ERR_clear_error();
    error("Argon2id indisponivel neste OpenSSL; use algorithm: scrypt.");
  }
  std::unique_ptr<EVP_KDF_CTX, decltype(&EVP_KDF_CTX_free)> ctx(
      EVP_KDF_CTX_new(kdf.get()), EVP_KDF_CTX_free);
  if (!ctx)
    error("nao foi possivel criar o contexto de derivacao.");
  unsigned memory = cost.memory, iterations = cost.iterations,
           lanes = cost.parallelism, threads = 1, earlyClean = 1,
           version = 0x13;
  OSSL_PARAM params[] = {
      OSSL_PARAM_construct_octet_string(
          "pass", const_cast<char *>(password.data()), password.size()),
      OSSL_PARAM_construct_octet_string(
          "salt", const_cast<unsigned char *>(salt.data()), salt.size()),
      OSSL_PARAM_construct_uint("memcost", &memory),
      OSSL_PARAM_construct_uint("iter", &iterations),
      OSSL_PARAM_construct_uint("lanes", &lanes),
      OSSL_PARAM_construct_uint("threads", &threads),
      OSSL_PARAM_construct_uint("early_clean", &earlyClean),
      OSSL_PARAM_construct_uint("version", &version),
      OSSL_PARAM_construct_end()};
  if (EVP_KDF_derive(ctx.get(), result.data.data(), result.data.size(),
                     params) != 1)
    error("nao foi possivel derivar a senha com Argon2id.");
}
std::string b64(const unsigned char *data, std::size_t size) {
  return ByteBuffer(std::vector<std::uint8_t>(data, data + size))
      .executarMetodo("toBase64", {})
      .texto;
}
unsigned integer(const std::string &field) {
  unsigned result = 0;
  const auto parsed =
      std::from_chars(field.data(), field.data() + field.size(), result);
  if (parsed.ec != std::errc{} || parsed.ptr != field.data() + field.size() ||
      field.empty() || (field.size() > 1 && field[0] == '0'))
    error("custo invalido no registro.");
  return result;
}
} // namespace
std::string hash(const std::string &password, const Value &options) {
  checkPassword(password);
  Cost cost;
  if (!argonAvailable()) {
    cost.algorithm = "scrypt";
    cost.memory = 131072;
    cost.iterations = 8;
  }
  FunctionSpec spec;
  spec.name = "crypto.password.hash.options";
  ParameterSpec algorithm("algorithm", {ValueType::STRING});
  algorithm.aliases = {"algoritmo"};
  algorithm.optional(Value::fromString(cost.algorithm));
  ParameterSpec memory("memoryKiB", {ValueType::NUMBER});
  memory.aliases = {"memoriaKiB"};
  memory.optional(Value::fromNumber(cost.memory));
  ParameterSpec iterations("iterations", {ValueType::NUMBER});
  iterations.aliases = {"iteracoes"};
  iterations.optional(Value::fromNumber(cost.iterations));
  ParameterSpec parallelism("parallelism", {ValueType::NUMBER});
  parallelism.aliases = {"paralelismo"};
  parallelism.optional(Value::fromNumber(1));
  spec.parameters = {algorithm, memory, iterations, parallelism};
  CallArguments fields;
  if (options.tipo != ValueType::NULL_VALUE) {
    if (options.tipo != ValueType::OBJECT || !options.objeto)
      error("opcoes devem ser objeto.");
    for (const auto &field : options.objeto->itens())
      fields.named.emplace(field);
  }
  auto values = spec.bind(fields);
  cost.algorithm = values[0].texto;
  if (cost.algorithm == "scrypt" && !fields.named.count("memoryKiB") &&
      !fields.named.count("memoriaKiB"))
    values[1] = Value::fromNumber(131072);
  if (cost.algorithm == "scrypt" && !fields.named.count("iterations") &&
      !fields.named.count("iteracoes"))
    values[2] = Value::fromNumber(8);
  for (std::size_t i = 1; i < values.size(); ++i)
    if (!std::isfinite(values[i].numero) || values[i].numero < 0 ||
        values[i].numero > 131072 ||
        values[i].numero != std::floor(values[i].numero))
      error("custos devem ser inteiros limitados.");
  cost.memory = static_cast<unsigned>(values[1].numero);
  cost.iterations = static_cast<unsigned>(values[2].numero);
  cost.parallelism = static_cast<unsigned>(values[3].numero);
  validate(cost);
  Salt salt{};
  if (RAND_bytes(salt.data(), static_cast<int>(salt.size())) != 1)
    error("gerador criptografico indisponivel.");
  Secret result;
  derive(password, salt, cost, result);
  return "$jls$1$" + cost.algorithm + "$" + std::to_string(cost.memory) + "$" +
         std::to_string(cost.iterations) + "$" +
         std::to_string(cost.parallelism) + "$" +
         b64(salt.data(), salt.size()) + "$" +
         b64(result.data.data(), result.data.size());
}
bool verify(const std::string &password, const std::string &record) {
  checkPassword(password);
  if (record.size() > 256)
    error("registro de senha excessivo.");
  std::vector<std::string> fields;
  std::size_t start = 0;
  for (std::size_t i = 0; i <= record.size(); ++i)
    if (i == record.size() || record[i] == '$') {
      fields.push_back(record.substr(start, i - start));
      start = i + 1;
    }
  if (fields.size() != 9 || !fields[0].empty() || fields[1] != "jls" ||
      fields[2] != "1")
    error("registro ou versao de senha invalido.");
  Cost cost{fields[3], integer(fields[4]), integer(fields[5]),
            integer(fields[6])};
  validate(cost);
  std::vector<std::uint8_t> saltBytes, hashBytes;
  try {
    saltBytes = ByteBuffer::decodeBase64(fields[7]);
    hashBytes = ByteBuffer::decodeBase64(fields[8]);
  } catch (const std::invalid_argument &) {
    error("Base64 invalido no registro de senha.");
  }
  if (saltBytes.size() != 16 || hashBytes.size() != 32)
    error("tamanhos invalidos no registro de senha.");
  Salt salt;
  std::copy(saltBytes.begin(), saltBytes.end(), salt.begin());
  Secret expected;
  derive(password, salt, cost, expected);
  return CRYPTO_memcmp(expected.data.data(), hashBytes.data(),
                       expected.data.size()) == 0;
}
} // namespace jls::password
