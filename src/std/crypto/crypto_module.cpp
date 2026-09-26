#include "crypto_module.hpp"

#include "../common/module_utils.hpp"
#include "../../runtime/module.hpp"

#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>

#include <array>
#include <cmath>
#include <iomanip>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace
{
using Bytes = std::vector<unsigned char>;

struct CtxDeleter { void operator()(EVP_CIPHER_CTX *ctx) const { EVP_CIPHER_CTX_free(ctx); } };
using CipherCtx = std::unique_ptr<EVP_CIPHER_CTX, CtxDeleter>;

Bytes aleatorios(std::size_t quantidade)
{
    Bytes dados(quantidade);
    if (quantidade && RAND_bytes(dados.data(), static_cast<int>(quantidade)) != 1)
        throw std::runtime_error("#crypto.random falhou no gerador criptográfico do sistema.");
    return dados;
}

std::string hexadecimal(const unsigned char *dados, std::size_t tamanho)
{
    std::ostringstream saida;
    saida << std::hex << std::setfill('0');
    for (std::size_t i = 0; i < tamanho; ++i) saida << std::setw(2) << static_cast<unsigned>(dados[i]);
    return saida.str();
}

std::string hash(const std::string &texto, const EVP_MD *algoritmo, const std::string &nome)
{
    std::array<unsigned char, EVP_MAX_MD_SIZE> resultado{};
    unsigned int tamanho = 0;
    EVP_MD_CTX *contexto = EVP_MD_CTX_new();
    if (!contexto) throw std::runtime_error("#crypto." + nome + " não conseguiu criar o contexto.");
    const bool ok = EVP_DigestInit_ex(contexto, algoritmo, nullptr) == 1 &&
                    EVP_DigestUpdate(contexto, texto.data(), texto.size()) == 1 &&
                    EVP_DigestFinal_ex(contexto, resultado.data(), &tamanho) == 1;
    EVP_MD_CTX_free(contexto);
    if (!ok) throw std::runtime_error("#crypto." + nome + " falhou.");
    return hexadecimal(resultado.data(), tamanho);
}

std::string base64Codificar(const Bytes &dados)
{
    if (dados.empty()) return "";
    std::string saida(4 * ((dados.size() + 2) / 3), '\0');
    const int tamanho = EVP_EncodeBlock(reinterpret_cast<unsigned char *>(saida.data()),
                                        dados.data(), static_cast<int>(dados.size()));
    if (tamanho < 0) throw std::runtime_error("#crypto.base64.codificar falhou.");
    saida.resize(static_cast<std::size_t>(tamanho));
    return saida;
}

std::string base64Codificar(const std::string &texto)
{
    return base64Codificar(Bytes(texto.begin(), texto.end()));
}

Bytes base64Decodificar(const std::string &texto)
{
    if (texto.empty()) return {};
    if (texto.size() % 4 != 0) throw std::runtime_error("#crypto.base64.decodificar recebeu Base64 inválido.");
    Bytes saida(3 * texto.size() / 4 + 1);
    const int bruto = EVP_DecodeBlock(saida.data(),
                                      reinterpret_cast<const unsigned char *>(texto.data()),
                                      static_cast<int>(texto.size()));
    if (bruto < 0) throw std::runtime_error("#crypto.base64.decodificar recebeu Base64 inválido.");
    std::size_t tamanho = static_cast<std::size_t>(bruto);
    if (!texto.empty() && texto.back() == '=') --tamanho;
    if (texto.size() > 1 && texto[texto.size() - 2] == '=') --tamanho;
    saida.resize(tamanho);
    return saida;
}

Bytes chaveAes(const std::string &texto)
{
    Bytes chave = base64Decodificar(texto);
    if (chave.size() != 32) throw std::runtime_error("#crypto.aes exige chave Base64 de 256 bits gerada por aes.chave().");
    return chave;
}

std::string aesCriptografar(const std::string &mensagem, const std::string &chaveTexto)
{
    const Bytes chave = chaveAes(chaveTexto);
    const Bytes nonce = aleatorios(12);
    CipherCtx contexto(EVP_CIPHER_CTX_new());
    if (!contexto) throw std::runtime_error("#crypto.aes não conseguiu criar o contexto.");
    Bytes cifrado(mensagem.size() + 16);
    int escritos = 0, final = 0;
    if (EVP_EncryptInit_ex(contexto.get(), EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1 ||
        EVP_CIPHER_CTX_ctrl(contexto.get(), EVP_CTRL_GCM_SET_IVLEN, static_cast<int>(nonce.size()), nullptr) != 1 ||
        EVP_EncryptInit_ex(contexto.get(), nullptr, nullptr, chave.data(), nonce.data()) != 1 ||
        EVP_EncryptUpdate(contexto.get(), cifrado.data(), &escritos,
                          reinterpret_cast<const unsigned char *>(mensagem.data()), static_cast<int>(mensagem.size())) != 1 ||
        EVP_EncryptFinal_ex(contexto.get(), cifrado.data() + escritos, &final) != 1)
        throw std::runtime_error("#crypto.aes.criptografar falhou.");
    cifrado.resize(static_cast<std::size_t>(escritos + final));
    std::array<unsigned char, 16> tag{};
    if (EVP_CIPHER_CTX_ctrl(contexto.get(), EVP_CTRL_GCM_GET_TAG, 16, tag.data()) != 1)
        throw std::runtime_error("#crypto.aes.criptografar não conseguiu autenticar a saída.");
    Bytes pacote;
    pacote.reserve(nonce.size() + cifrado.size() + tag.size());
    pacote.insert(pacote.end(), nonce.begin(), nonce.end());
    pacote.insert(pacote.end(), cifrado.begin(), cifrado.end());
    pacote.insert(pacote.end(), tag.begin(), tag.end());
    return base64Codificar(pacote);
}

std::string aesDescriptografar(const std::string &pacoteTexto, const std::string &chaveTexto)
{
    const Bytes chave = chaveAes(chaveTexto);
    const Bytes pacote = base64Decodificar(pacoteTexto);
    if (pacote.size() < 28) throw std::runtime_error("#crypto.aes.descriptografar recebeu pacote inválido.");
    const unsigned char *nonce = pacote.data();
    const std::size_t tamanhoCifrado = pacote.size() - 12 - 16;
    const unsigned char *tag = pacote.data() + 12 + tamanhoCifrado;
    CipherCtx contexto(EVP_CIPHER_CTX_new());
    if (!contexto) throw std::runtime_error("#crypto.aes não conseguiu criar o contexto.");
    Bytes aberto(tamanhoCifrado + 1);
    int escritos = 0, final = 0;
    if (EVP_DecryptInit_ex(contexto.get(), EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1 ||
        EVP_CIPHER_CTX_ctrl(contexto.get(), EVP_CTRL_GCM_SET_IVLEN, 12, nullptr) != 1 ||
        EVP_DecryptInit_ex(contexto.get(), nullptr, nullptr, chave.data(), nonce) != 1 ||
        EVP_DecryptUpdate(contexto.get(), aberto.data(), &escritos, pacote.data() + 12,
                          static_cast<int>(tamanhoCifrado)) != 1 ||
        EVP_CIPHER_CTX_ctrl(contexto.get(), EVP_CTRL_GCM_SET_TAG, 16, const_cast<unsigned char *>(tag)) != 1 ||
        EVP_DecryptFinal_ex(contexto.get(), aberto.data() + escritos, &final) != 1)
        throw std::runtime_error("#crypto.aes.descriptografar rejeitou chave ou dados adulterados.");
    aberto.resize(static_cast<std::size_t>(escritos + final));
    return std::string(aberto.begin(), aberto.end());
}
}

Module *CryptoModule::criar()
{
    auto *crypto = new Module("crypto");
    auto *base64 = new Module("crypto.base64");
    auto *hmac = new Module("crypto.hmac");
    auto *aes = new Module("crypto.aes");

    crypto->definirNativo("sha1", [](const std::vector<Value> &a) { ModuleUtils::quantidade(a, 1, 1, "crypto.sha1"); return Value::fromString(hash(ModuleUtils::texto(a, 0, "crypto.sha1"), EVP_sha1(), "sha1")); });
    crypto->definirNativo("sha256", [](const std::vector<Value> &a) { ModuleUtils::quantidade(a, 1, 1, "crypto.sha256"); return Value::fromString(hash(ModuleUtils::texto(a, 0, "crypto.sha256"), EVP_sha256(), "sha256")); });
    crypto->definirNativo("sha512", [](const std::vector<Value> &a) { ModuleUtils::quantidade(a, 1, 1, "crypto.sha512"); return Value::fromString(hash(ModuleUtils::texto(a, 0, "crypto.sha512"), EVP_sha512(), "sha512")); });
    crypto->definirNativo("uuid", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 0, 0, "crypto.uuid");
        Bytes id = aleatorios(16); id[6] = static_cast<unsigned char>((id[6] & 0x0f) | 0x40); id[8] = static_cast<unsigned char>((id[8] & 0x3f) | 0x80);
        const std::string hex = hexadecimal(id.data(), id.size());
        return Value::fromString(hex.substr(0, 8) + "-" + hex.substr(8, 4) + "-" + hex.substr(12, 4) + "-" + hex.substr(16, 4) + "-" + hex.substr(20));
    });
    crypto->definirNativo("random", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "crypto.random");
        const double valor = ModuleUtils::numero(a, 0, "crypto.random");
        if (valor < 0 || valor > 1048576 || std::floor(valor) != valor) throw std::runtime_error("#crypto.random exige tamanho inteiro entre 0 e 1048576.");
        return Value::fromString(base64Codificar(aleatorios(static_cast<std::size_t>(valor))));
    });
    base64->definirNativo("codificar", [](const std::vector<Value> &a) { ModuleUtils::quantidade(a, 1, 1, "crypto.base64.codificar"); return Value::fromString(base64Codificar(ModuleUtils::texto(a, 0, "crypto.base64.codificar"))); });
    base64->definirNativo("decodificar", [](const std::vector<Value> &a) { ModuleUtils::quantidade(a, 1, 1, "crypto.base64.decodificar"); const Bytes b = base64Decodificar(ModuleUtils::texto(a, 0, "crypto.base64.decodificar")); return Value::fromString(std::string(b.begin(), b.end())); });
    hmac->definirNativo("sha256", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 2, 2, "crypto.hmac.sha256");
        const std::string mensagem = ModuleUtils::texto(a, 0, "crypto.hmac.sha256");
        const std::string segredo = ModuleUtils::texto(a, 1, "crypto.hmac.sha256");
        std::array<unsigned char, EVP_MAX_MD_SIZE> saida{}; unsigned int tamanho = 0;
        if (!HMAC(EVP_sha256(), segredo.data(), static_cast<int>(segredo.size()),
                  reinterpret_cast<const unsigned char *>(mensagem.data()), mensagem.size(), saida.data(), &tamanho))
            throw std::runtime_error("#crypto.hmac.sha256 falhou.");
        return Value::fromString(hexadecimal(saida.data(), tamanho));
    });
    aes->definirNativo("chave", [](const std::vector<Value> &a) { ModuleUtils::quantidade(a, 0, 0, "crypto.aes.chave"); return Value::fromString(base64Codificar(aleatorios(32))); });
    aes->definirNativo("criptografar", [](const std::vector<Value> &a) { ModuleUtils::quantidade(a, 2, 2, "crypto.aes.criptografar"); return Value::fromString(aesCriptografar(ModuleUtils::texto(a, 0, "crypto.aes.criptografar"), ModuleUtils::texto(a, 1, "crypto.aes.criptografar"))); });
    aes->definirNativo("descriptografar", [](const std::vector<Value> &a) { ModuleUtils::quantidade(a, 2, 2, "crypto.aes.descriptografar"); return Value::fromString(aesDescriptografar(ModuleUtils::texto(a, 0, "crypto.aes.descriptografar"), ModuleUtils::texto(a, 1, "crypto.aes.descriptografar"))); });

    crypto->definir("base64", Value::fromModule(base64));
    crypto->definir("hmac", Value::fromModule(hmac));
    crypto->definir("aes", Value::fromModule(aes));
    return crypto;
}
