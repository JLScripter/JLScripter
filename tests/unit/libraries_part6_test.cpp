#include "diagnostics/runtime_error.hpp"
#include "runtime/core/byte_buffer.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/object.hpp"
#include "runtime/time/time_runtime.hpp"
#include "std/compress/archive_service.hpp"
#include "std/crypto/crypto_module.hpp"
#include "std/crypto/password_hash.hpp"
#include "std/xml/xml_module.hpp"
#include <chrono>
#include <iostream>
#include <limits>
#include <openssl/evp.h>
#include <thread>
#ifdef _WIN32
#include <windows.h>
#endif
namespace {
int tests = 0;
void check(bool value, const char *message) {
  if (!value)
    throw std::runtime_error(message);
  ++tests;
}
template <class F> void denied(F operation) {
  try {
    operation();
  } catch (const JLRuntimeError &) {
    ++tests;
    return;
  }
  throw std::runtime_error("Expected typed rejection");
}
Value string(const std::string &text) { return Value::fromString(text); }
} // namespace
int main() {
  try {
    std::unique_ptr<Module> crypto(CryptoModule::criar()),
        xml(XmlModule::criar());
    auto *aes = crypto->obter("aes").modulo;
    const auto key = string("AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=");
    const auto packet = aes->executarNativo(
        "encrypt", std::vector<Value>{string("native test"), key});
    check(
        aes->executarNativo("decrypt", std::vector<Value>{packet, key}).texto ==
            "native test",
        "AES roundtrip");
    // Independently generate the old, unversioned wire format using OpenSSL.
    unsigned char nonce[12]{}, rawKey[32]{}, cipher[64]{}, tag[16]{};
    int length = 0, tail = 0;
    const char *plaintext = "legacy packet";
    std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)> ctx(
        EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    check(ctx && EVP_EncryptInit_ex(ctx.get(), EVP_aes_256_gcm(), nullptr,
                                    rawKey, nonce) == 1,
          "Legacy fixture init");
    check(EVP_EncryptUpdate(ctx.get(), cipher, &length,
                            reinterpret_cast<const unsigned char *>(plaintext),
                            13) == 1,
          "Legacy fixture encryption");
    check(EVP_EncryptFinal_ex(ctx.get(), cipher + length, &tail) == 1 &&
              EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_GET_TAG, 16, tag) ==
                  1,
          "Legacy fixture tag");
    std::vector<std::uint8_t> bytes(nonce, nonce + 12);
    bytes.insert(bytes.end(), cipher, cipher + length + tail);
    bytes.insert(bytes.end(), tag, tag + 16);
    const auto old = ByteBuffer(bytes).executarMetodo("toBase64", {});
    check(aes->executarNativo("decrypt", std::vector<Value>{old, key}).texto ==
              plaintext,
          "Legacy compatibility");
    denied([&] {
      crypto->executarNativo("random",
                             std::vector<Value>{Value::fromNumber(
                                 std::numeric_limits<double>::quiet_NaN())});
    });
    denied([&] {
      crypto->executarNativo("random",
                             std::vector<Value>{Value::fromNumber(
                                 std::numeric_limits<double>::infinity())});
    });
    denied([&] {
      crypto->executarNativo(
          "sha256",
          std::vector<Value>{string(std::string(64U * 1024 * 1024 + 1, 'x'))});
    });
    // Fixed independent OpenSSL CLI vector; no user password or key.
    const std::string record =
        "$jls$1$argon2id$19456$2$1$MTIzNDU2Nzg5MDEyMzQ1Ng==$oJlu3/"
        "sZni5ihFRglO8AWsCDYVdZV2vFBiwrLtbSNYM=";
    check(jls::password::verify("test", record), "Argon2id independent vector");
    check(!jls::password::verify("wrong", record), "Password mismatch");
    denied([&] {
      jls::password::verify("test", "$jls$1$argon2id$99999999$2$1$a$b");
    });
    denied([&] {
      xml->executarNativo(
          "parse", std::vector<Value>{string(std::string("<r>\xff</r>", 8))});
    });
    auto cycle = std::make_shared<Object>();
    Value cyclic = Value::fromOwnedObject(cycle);
    cycle->definir("loop", cyclic);
    denied([&] { xml->executarNativo("create", std::vector<Value>{cyclic}); });
    cycle->limpar();
    using namespace jls::compression;
    Limits limits;
    limits.ratio = 10000;
    const Bytes plain = {'a', 'b', 'c'};
    const auto zipped = gzip(plain, limits);
    check(gunzip(zipped, limits) == plain, "GZIP native roundtrip");
    auto corrupt = zipped;
    corrupt[corrupt.size() - 8] ^= 1;
    denied([&] { gunzip(corrupt, limits); });
    TimeRuntime::solicitarParada();
    denied([&] { gzip(plain, limits); });
    TimeRuntime::limparParadaSolicitada();
    Limits shortTimeout;
    shortTimeout.milliseconds = 1;
    Budget budget(shortTimeout, 1);
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    denied([&] { budget.check(); });
#ifdef _WIN32
    DWORD before = 0, after = 0;
    check(GetProcessHandleCount(GetCurrentProcess(), &before) != 0,
          "Read handle count");
#endif
    for (int i = 0; i < 200; ++i) {
      denied([&] { gunzip(corrupt, limits); });
      denied([&] {
        xml->executarNativo("parse",
                            std::vector<Value>{string("<r a='1'b='2'/>")});
      });
      denied([&] {
        aes->executarNativo("decrypt", std::vector<Value>{string("bad"), key});
      });
    }
#ifdef _WIN32
    check(GetProcessHandleCount(GetCurrentProcess(), &after) != 0 &&
              after <= before + 2,
          "Native failure path leaked Windows handles");
#endif
    // Existing Module uses borrowed namespace pointers. Release factory-owned
    // submodules here.
    delete crypto->obter("base64").modulo;
    delete crypto->obter("hmac").modulo;
    delete crypto->obter("password").modulo;
    delete aes;
    std::cout << tests
              << " native checks passed (legacy AES, independent Argon2id, "
                 "limits, cycles, cancellation, timeout, repeated failures).\n";
    return 0;
  } catch (const std::exception &error) {
    TimeRuntime::limparParadaSolicitada();
    std::cerr << error.what() << '\n';
    return 1;
  }
}
