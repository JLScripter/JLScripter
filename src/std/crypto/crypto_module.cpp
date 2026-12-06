#include "std/crypto/crypto_module.hpp"

#include "runtime/core/byte_buffer.hpp"
#include "runtime/core/module.hpp"
#include "std/common/module_utils.hpp"
#include "std/crypto/password_hash.hpp"
#include <algorithm>
#include <openssl/crypto.h>
#include <string_view>

#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>

#include <array>
#include <cmath>
#include <iomanip>
#include <limits>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace {
    using Bytes = std::vector < unsigned char >;
    constexpr std::size_t maxCryptoInput = 64U * 1024 * 1024;
    constexpr std::string_view envelope = "JLS-AES:1:A256GCM:12:16:";
    [[noreturn]] void cryptoError(const std::string & message,
        const std::string & function = "crypto") {
        throw JLRuntimeError(
            JLErrorCode::ARGUMENT, message, function, {
        }, {
    }, {
}, {
},
"Confira os tipos, limites e o formato criptografico documentado.");
}
int sslLength(std::size_t size) {
    if (size > static_cast < std::size_t >(std::numeric_limits < int >::max()))
    cryptoError("CryptoSizeError: comprimento excede o limite do OpenSSL.");
    return static_cast < int >(size);
}
std::string_view binaryInput(const Value & value, const std::string & function) {
    NativeValidation::parameter(
        value, ParameterSpec("data", {
            ValueType::STRING,
            ValueType::BYTES
            }),
        function);
    const auto size = value.tipo == ValueType::STRING?value.texto.size()
    : value.bytes?value.bytes->data().size()
    : 0;
    if (size > maxCryptoInput)
    cryptoError("CryptoSizeError: entrada excede 64 MiB.", function);
    if (value.tipo == ValueType::STRING)
    return value.texto;
    if (!value.bytes)
    cryptoError("CryptoTypeError: buffer invalido.", function);
    return {
        reinterpret_cast < const char * >(value.bytes->data().data()),
        size
    };
}
const std::string & text(const std::vector < Value > & args, std::size_t index,
    const char * function) {
    NativeValidation::parameter(
        args.at(index), ParameterSpec("text", {
            ValueType::STRING
            }), function);
    if (args[index].texto.size() > maxCryptoInput * 2)
    cryptoError("CryptoSizeError: texto excessivo.", function);
    return args[index].texto;
}
struct Sensitive {
    Bytes data;
    explicit Sensitive(Bytes value): data(std::move(value)) {
}
~Sensitive() {
    if (!data.empty())
    OPENSSL_cleanse(data.data(), data.size());
}
};
struct CtxDeleter {
    void operator()(EVP_CIPHER_CTX * ctx) const {
        EVP_CIPHER_CTX_free(ctx);
    }
};
using CipherCtx = std::unique_ptr < EVP_CIPHER_CTX,
CtxDeleter >;
Bytes aleatorios(std::size_t size) {
    if (size > 1048576)
    cryptoError("CryptoSizeError: random exige no maximo 1 MiB.");
    Bytes data(size);
    for (std::size_t at = 0; at < size;) {
        const auto count = std::min < std::size_t >(65536, size - at);
        if (RAND_bytes(data.data() + at, sslLength(count)) != 1)
        cryptoError("CryptoRandomError: gerador criptografico indisponivel.");
        at += count;
    }
    return data;
}
std::string hexadecimal(const unsigned char * data, std::size_t size) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string result(size * 2, '0');
    for (std::size_t i = 0; i < size; ++i) {
        result[2 * i] = digits[data[i] >> 4];
        result[2 * i + 1] = digits[data[i] & 15];
    }
    return result;
}
std::string hash(std::string_view text, const EVP_MD * algorithm,
    const std::string & name) {
    std::array < unsigned char,
    EVP_MAX_MD_SIZE > result {
};
unsigned length = 0;
std::unique_ptr < EVP_MD_CTX,
decltype(& EVP_MD_CTX_free) > ctx(EVP_MD_CTX_new(),
    EVP_MD_CTX_free);
if (!ctx || EVP_DigestInit_ex(ctx.get(), algorithm, nullptr) != 1 ||
    EVP_DigestUpdate(ctx.get(), text.data(), text.size()) != 1 ||
    EVP_DigestFinal_ex(ctx.get(), result.data(), & length) != 1)
cryptoError("CryptoDigestError: nao foi possivel calcular o resumo.",
    "crypto." + name);
return hexadecimal(result.data(), length);
}
std::string base64Codificar(const Bytes & bytes) {
    return ByteBuffer(bytes).executarMetodo("toBase64", {
    }).texto;
}
std::string base64Codificar(std::string_view text) {
    return base64Codificar(Bytes(text.begin(), text.end()));
}
Bytes base64Decodificar(const std::string & text) {
    if (text.size() >((maxCryptoInput + 64 + 2) / 3) * 4)
    cryptoError("CryptoSizeError: pacote codificado excessivo.");
    try {
        return ByteBuffer::decodeBase64(text);
    } catch (const std::invalid_argument &) {
        cryptoError("CryptoFormatError: Base64 invalido.", "crypto.base64.decode");
    }
}
Sensitive chaveAes(const std::string & text) {
    if (text.size() != 44)
    cryptoError("CryptoKeyError: chave deve ser Base64 canonico de 32 bytes.",
        "crypto.aes");
    Bytes key = base64Decodificar(text);
    if (key.size() != 32) {
        if (!key.empty())
        OPENSSL_cleanse(key.data(), key.size());
        cryptoError("CryptoKeyError: chave deve conter 32 bytes.", "crypto.aes");
    }
    return Sensitive(std::move(key));
}
std::string aesCriptografar(const std::string & message,
    const std::string & encodedKey) {
    if (message.size() > maxCryptoInput)
    cryptoError("CryptoSizeError: mensagem excede 64 MiB.",
        "crypto.aes.encrypt");
    const auto key = chaveAes(encodedKey);
    const auto nonce = aleatorios(12);
    CipherCtx ctx(EVP_CIPHER_CTX_new());
    if (!ctx || EVP_EncryptInit_ex(ctx.get(), EVP_aes_256_gcm(), nullptr,
        key.data.data(), nonce.data()) != 1)
    cryptoError("CryptoEncryptError: inicializacao falhou.",
        "crypto.aes.encrypt");
    int count = 0;
    if (EVP_EncryptUpdate(
        ctx.get(), nullptr, & count,
        reinterpret_cast < const unsigned char * >(envelope.data()),
        sslLength(envelope.size())) != 1)
    cryptoError("CryptoEncryptError: cabecalho nao autenticado.");
    Bytes encrypted(message.size() + 16);
    std::size_t written = 0;
    for (std::size_t at = 0; at < message.size();) {
        const auto size = std::min < std::size_t >(1024 * 1024, message.size() - at);
        if (EVP_EncryptUpdate(
            ctx.get(), encrypted.data() + written, & count,
            reinterpret_cast < const unsigned char * >(message.data() + at),
            sslLength(size)) != 1)
        cryptoError("CryptoEncryptError: criptografia falhou.");
        written += static_cast < std::size_t >(count);
        at += size;
    }
    if (EVP_EncryptFinal_ex(ctx.get(), encrypted.data() + written, & count) != 1)
    cryptoError("CryptoEncryptError: finalizacao falhou.");
    encrypted.resize(written + static_cast < std::size_t >(count));
    std::array < unsigned char,
    16 > tag {
};
if (EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_GET_TAG, 16, tag.data()) != 1)
cryptoError("CryptoEncryptError: tag indisponivel.");
Bytes packet;
packet.reserve(nonce.size() + encrypted.size() + tag.size());
packet.insert(packet.end(), nonce.begin(), nonce.end());
packet.insert(packet.end(), encrypted.begin(), encrypted.end());
packet.insert(packet.end(), tag.begin(), tag.end());
return std::string(envelope) + base64Codificar(packet);
}
std::string aesDescriptografar(const std::string & text,
    const std::string & encodedKey) {
    const auto key = chaveAes(encodedKey);
    const bool versioned = text.rfind("JLS-AES:", 0) == 0;
    if (versioned && text.compare(0, envelope.size(), envelope) != 0)
    cryptoError("CryptoFormatError: versao ou parametros AES nao suportados.",
        "crypto.aes.decrypt");
    const auto packet =
    base64Decodificar(versioned?text.substr(envelope.size()): text);
    if (packet.size() < 28 || packet.size() - 28 > maxCryptoInput)
    cryptoError("CryptoFormatError: pacote truncado ou excessivo.",
        "crypto.aes.decrypt");
    const auto size = packet.size() - 28;
    CipherCtx ctx(EVP_CIPHER_CTX_new());
    Sensitive plain(Bytes(size + 16));
    const auto fail = []() {
        cryptoError(
            "CryptoAuthenticationError: chave incorreta ou dados adulterados.",
            "crypto.aes.decrypt");
    };
    if (!ctx || EVP_DecryptInit_ex(ctx.get(), EVP_aes_256_gcm(), nullptr,
        key.data.data(), packet.data()) != 1)
    fail();
    int count = 0;
    if (versioned && EVP_DecryptUpdate(
        ctx.get(), nullptr, & count,
        reinterpret_cast < const unsigned char * >(envelope.data()),
        sslLength(envelope.size())) != 1)
    fail();
    std::size_t written = 0;
    for (std::size_t at = 0; at < size;) {
        const auto chunk = std::min < std::size_t >(1024 * 1024, size - at);
        if (EVP_DecryptUpdate(ctx.get(), plain.data.data() + written, & count,
            packet.data() + 12 + at, sslLength(chunk)) != 1)
        fail();
        at += chunk;
        written += static_cast < std::size_t >(count);
    }
    if (EVP_CIPHER_CTX_ctrl(
        ctx.get(), EVP_CTRL_GCM_SET_TAG, 16,
        const_cast < unsigned char * >(packet.data() + 12 + size)) != 1 ||
        EVP_DecryptFinal_ex(ctx.get(), plain.data.data() + written, & count) != 1)
    fail();
    return std::string(reinterpret_cast < const char * >(plain.data.data()),
        written + static_cast < std::size_t >(count));
}
}
// namespace

Module * CryptoModule::criar() {
    auto * crypto = new Module("crypto");
    auto * base64 = new Module("crypto.base64");
    auto * hmac = new Module("crypto.hmac");
    auto * aes = new Module("crypto.aes");

    for (const auto & entry: std::vector < std::pair < std::string, const EVP_MD * >> {
        {
            "sha1",
            EVP_sha1()
            },
            {
                "sha256",
                EVP_sha256()
            },
            {
                "sha512",
                EVP_sha512()
            }
        }) {
        FunctionSpec spec;
        spec.name = entry.first;
        spec.parameters = {
            ParameterSpec("data", {
                ValueType::STRING,
                ValueType::BYTES
                })
        };
        spec.parameters[0].aliases = {
            "dados",
            "texto"
        };
        spec.returns.types = {
            ValueType::STRING
        };
        crypto->definirNativo(std::move(spec), [entry](
            const std::vector < Value > & a) {
            return Value::fromString(hash(binaryInput(a[0], "crypto." + entry.first),
                entry.second, entry.first));
            });
    }
    crypto->definirNativo("uuid", [](const std::vector < Value > & a) {
        ModuleUtils::quantidade(a, 0, 0, "crypto.uuid");
            Bytes id = aleatorios(16);
            id[6] = static_cast < unsigned char >((id[6] & 0x0f) | 0x40);
            id[8] = static_cast < unsigned char >((id[8] & 0x3f) | 0x80);
            const std::string hex = hexadecimal(id.data(), id.size());
            return Value::fromString(hex.substr(0, 8) + "-" + hex.substr(8, 4) + "-" +
                hex.substr(12, 4) + "-" + hex.substr(16, 4) + "-" +
                hex.substr(20));
        });
    crypto->definirNativo("random", [](const std::vector < Value > & a) {
        ModuleUtils::quantidade(a, 1, 1, "crypto.random");
            const double valor = ModuleUtils::numero(a, 0, "crypto.random");
            if (!std::isfinite(valor) || valor < 0 || valor > 1048576 ||
                std::floor(valor) != valor)
            cryptoError(
                "CryptoSizeError: random exige tamanho inteiro entre 0 e 1048576.");
            return Value::fromString(
                base64Codificar(aleatorios(static_cast < std::size_t >(valor))));
        });
    base64->definirNativo("codificar", [](const std::vector < Value > & a) {
        ModuleUtils::quantidade(a, 1, 1, "crypto.base64.codificar");
            return Value::fromString(
                base64Codificar(binaryInput(a[0], "crypto.base64.codificar")));
        });
    base64->definirNativo("decodificar", [](const std::vector < Value > & a) {
        ModuleUtils::quantidade(a, 1, 1, "crypto.base64.decodificar");
            const Bytes b = base64Decodificar(
                ModuleUtils::texto(a, 0, "crypto.base64.decodificar"));
            return Value::fromString(std::string(b.begin(), b.end()));
        });
    FunctionSpec decodeBytes;
    decodeBytes.name = "decodeBytes";
    decodeBytes.aliases = {
        "decodificarBytes"
    };
    decodeBytes.parameters = {
        ParameterSpec("data", {
            ValueType::STRING
            })
    };
    decodeBytes.parameters[0].aliases = {
        "dados",
        "texto"
    };
    decodeBytes.returns.types = {
        ValueType::BYTES
    };
    base64->definirNativo(
        std::move(decodeBytes), [](const std::vector < Value > & a) {
            return Value::fromBytes(base64Decodificar(a[0].texto));
        });
    hmac->definirNativo("sha256", [](const std::vector < Value > & a) {
        ModuleUtils::quantidade(a, 2, 2, "crypto.hmac.sha256");
            const auto & mensagem = text(a, 0, "crypto.hmac.sha256");
            const auto & segredo = text(a, 1, "crypto.hmac.sha256");
            std::array < unsigned char,
            EVP_MAX_MD_SIZE > saida {
        };
        unsigned int tamanho = 0;
        if (!HMAC(EVP_sha256(), segredo.data(), sslLength(segredo.size()),
            reinterpret_cast < const unsigned char * >(mensagem.data()),
            mensagem.size(), saida.data(), & tamanho))
        cryptoError("CryptoHmacError: nao foi possivel calcular HMAC.",
            "crypto.hmac.sha256");
        return Value::fromString(hexadecimal(saida.data(), tamanho));
    });
aes->definirNativo("chave", [](const std::vector < Value > & a) {
    ModuleUtils::quantidade(a, 0, 0, "crypto.aes.chave");
        return Value::fromString(base64Codificar(aleatorios(32)));
    });
aes->definirNativo("criptografar", [](const std::vector < Value > & a) {
    ModuleUtils::quantidade(a, 2, 2, "crypto.aes.criptografar");
        return Value::fromString(
            aesCriptografar(text(a, 0, "crypto.aes.criptografar"),
                text(a, 1, "crypto.aes.criptografar")));
    });
aes->definirNativo("descriptografar", [](const std::vector < Value > & a) {
    ModuleUtils::quantidade(a, 2, 2, "crypto.aes.descriptografar");
        return Value::fromString(
            aesDescriptografar(text(a, 0, "crypto.aes.descriptografar"),
                text(a, 1, "crypto.aes.descriptografar")));
    });

base64->definirAliasNativo("encode", "codificar");
base64->definirAliasNativo("decode", "decodificar");
aes->definirAliasNativo("key", "chave");
aes->definirAliasNativo("encrypt", "criptografar");
aes->definirAliasNativo("decrypt", "descriptografar");

auto * password = new Module("crypto.password");
password->definirNativo("criar", [](const std::vector < Value > & a) {
    ModuleUtils::quantidade(a, 1, 2, "crypto.password.hash");
        return Value::fromString(
            jls::password::hash(text(a, 0, "crypto.password.hash"),
                a.size() == 2?a[1]: Value::null()));
    });
password->definirAliasNativo("hash", "criar");
password->definirNativo("verificar", [](const std::vector < Value > & a) {
    ModuleUtils::quantidade(a, 2, 2, "crypto.password.verify");
        return Value::fromBoolean(
            jls::password::verify(text(a, 0, "crypto.password.verify"),
                text(a, 1, "crypto.password.verify")));
    });
password->definirAliasNativo("verify", "verificar");
crypto->definir("senha", Value::fromModule(password));
crypto->definir("password", Value::fromModule(password));
crypto->definir("base64", Value::fromModule(base64));
crypto->definir("hmac", Value::fromModule(hmac));
crypto->definir("aes", Value::fromModule(aes));
return crypto;
}
