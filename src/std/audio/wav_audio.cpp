#include "wav_audio.hpp"

#include "../common/module_utils.hpp"
#include "../../runtime/call_arguments.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>

namespace
{
std::uint16_t ler16(std::istream &entrada)
{
    unsigned char b[2]; entrada.read(reinterpret_cast<char *>(b), 2);
    if (!entrada) throw std::runtime_error("#audio.abrir encontrou WAV truncado.");
    return static_cast<std::uint16_t>(b[0] | (b[1] << 8));
}
std::uint32_t ler32(std::istream &entrada)
{
    unsigned char b[4]; entrada.read(reinterpret_cast<char *>(b), 4);
    if (!entrada) throw std::runtime_error("#audio.abrir encontrou WAV truncado.");
    return static_cast<std::uint32_t>(b[0] | (b[1] << 8) | (b[2] << 16) | (static_cast<std::uint32_t>(b[3]) << 24));
}
void escrever16(std::ostream &saida, std::uint16_t v)
{
    const unsigned char b[2] = {static_cast<unsigned char>(v), static_cast<unsigned char>(v >> 8)};
    saida.write(reinterpret_cast<const char *>(b), 2);
}
void escrever32(std::ostream &saida, std::uint32_t v)
{
    const unsigned char b[4] = {static_cast<unsigned char>(v), static_cast<unsigned char>(v >> 8), static_cast<unsigned char>(v >> 16), static_cast<unsigned char>(v >> 24)};
    saida.write(reinterpret_cast<const char *>(b), 4);
}
std::int64_t duracaoMs(const Value &valor, const std::string &nome)
{
    if (valor.tipo == ValueType::DURATION) return valor.duracaoMs;
    if (valor.tipo == ValueType::NUMBER && std::isfinite(valor.numero) && valor.numero >= 0)
        return static_cast<std::int64_t>(std::llround(valor.numero * 1000.0));
    throw std::runtime_error("ArgumentError: #audio." + nome + " exige duração, como 10 segundos.");
}
}

WavAudio::WavAudio(const std::string &caminho) : NativeObject("audio.wav")
{
    std::ifstream entrada(caminho, std::ios::binary);
    if (!entrada) throw std::runtime_error("Arquivo não encontrado: " + caminho + " (#audio.abrir)");
    char id[4]; entrada.read(id, 4);
    if (!entrada || std::memcmp(id, "RIFF", 4) != 0) throw std::runtime_error("#audio.abrir: arquivo não é RIFF/WAV.");
    (void)ler32(entrada); entrada.read(id, 4);
    if (!entrada || std::memcmp(id, "WAVE", 4) != 0) throw std::runtime_error("#audio.abrir: formato WAVE ausente.");
    bool temFormato = false, temDados = false;
    while (entrada && (!temFormato || !temDados))
    {
        entrada.read(id, 4); if (!entrada) break;
        const std::uint32_t tamanho = ler32(entrada);
        if (std::memcmp(id, "fmt ", 4) == 0)
        {
            if (tamanho < 16) throw std::runtime_error("#audio.abrir: chunk fmt inválido.");
            const std::uint16_t formato = ler16(entrada);
            canaisAudio = ler16(entrada); taxaAudio = ler32(entrada);
            (void)ler32(entrada); (void)ler16(entrada); bitsAudio = ler16(entrada);
            if (tamanho > 16) entrada.seekg(tamanho - 16, std::ios::cur);
            if (formato != 1 || (bitsAudio != 8 && bitsAudio != 16 && bitsAudio != 24 && bitsAudio != 32))
                throw std::runtime_error("#audio.abrir suporta WAV PCM de 8, 16, 24 ou 32 bits.");
            temFormato = true;
        }
        else if (std::memcmp(id, "data", 4) == 0)
        {
            if (tamanho > 512U * 1024U * 1024U) throw std::runtime_error("#audio.abrir bloqueou áudio maior que 512 MiB.");
            dados.resize(tamanho); entrada.read(reinterpret_cast<char *>(dados.data()), tamanho);
            if (!entrada) throw std::runtime_error("#audio.abrir encontrou dados PCM truncados.");
            temDados = true;
        }
        else entrada.seekg(tamanho, std::ios::cur);
        if (tamanho & 1U) entrada.seekg(1, std::ios::cur);
    }
    if (!temFormato || !temDados || canaisAudio == 0 || taxaAudio == 0 || dados.size() % (canaisAudio * bytesPorAmostra()) != 0)
        throw std::runtime_error("#audio.abrir encontrou estrutura WAV inválida.");
}

std::uint16_t WavAudio::bytesPorAmostra() const { return static_cast<std::uint16_t>(bitsAudio / 8); }
std::uint64_t WavAudio::quadros() const { return dados.size() / (canaisAudio * bytesPorAmostra()); }
bool WavAudio::possuiPropriedade(const std::string &nome) const { return nome == "duracao" || nome == "canais" || nome == "taxa"; }
Value WavAudio::obterPropriedade(const std::string &nome) const
{
    if (nome == "duracao") return Value::fromDuration(static_cast<std::int64_t>(quadros() * 1000 / taxaAudio));
    if (nome == "canais") return Value::fromNumber(canaisAudio);
    if (nome == "taxa") return Value::fromNumber(taxaAudio);
    return NativeObject::obterPropriedade(nome);
}
bool WavAudio::possuiMetodo(const std::string &nome) const { return nome == "cortar" || nome == "volume" || nome == "salvar"; }

void WavAudio::cortar(std::int64_t inicioMs, std::int64_t fimMs)
{
    const std::int64_t totalMs = static_cast<std::int64_t>(quadros() * 1000 / taxaAudio);
    if (inicioMs < 0 || fimMs <= inicioMs || fimMs > totalMs) throw std::runtime_error("#audio.cortar recebeu intervalo fora da duração do áudio.");
    const std::uint64_t inicioQuadro = static_cast<std::uint64_t>(inicioMs) * taxaAudio / 1000;
    const std::uint64_t fimQuadro = std::min<std::uint64_t>(quadros(), static_cast<std::uint64_t>(fimMs) * taxaAudio / 1000);
    const std::size_t bytesQuadro = canaisAudio * bytesPorAmostra();
    std::vector<unsigned char> recorte(dados.begin() + inicioQuadro * bytesQuadro, dados.begin() + fimQuadro * bytesQuadro);
    dados.swap(recorte);
}

void WavAudio::volume(double percentual)
{
    if (!std::isfinite(percentual) || percentual < 0 || percentual > 400) throw std::runtime_error("#audio.volume aceita percentual entre 0 e 400.");
    const double ganho = percentual / 100.0;
    if (bitsAudio == 8)
    {
        for (auto &amostra : dados) amostra = static_cast<unsigned char>(std::clamp(std::lround((amostra - 128) * ganho + 128), 0L, 255L));
        return;
    }
    const int bytes = bytesPorAmostra();
    const std::int64_t minimo = -(static_cast<std::int64_t>(1) << (bitsAudio - 1));
    const std::int64_t maximo = (static_cast<std::int64_t>(1) << (bitsAudio - 1)) - 1;
    for (std::size_t i = 0; i < dados.size(); i += bytes)
    {
        std::int64_t valor = 0;
        for (int b = 0; b < bytes; ++b) valor |= static_cast<std::int64_t>(dados[i + b]) << (8 * b);
        if (valor & (static_cast<std::int64_t>(1) << (bitsAudio - 1))) valor |= ~((static_cast<std::int64_t>(1) << bitsAudio) - 1);
        valor = std::clamp<std::int64_t>(std::llround(valor * ganho), minimo, maximo);
        for (int b = 0; b < bytes; ++b) dados[i + b] = static_cast<unsigned char>((static_cast<std::uint64_t>(valor) >> (8 * b)) & 0xff);
    }
}

void WavAudio::salvar(const std::string &caminho) const
{
    std::string extensao = std::filesystem::path(caminho).extension().string();
    std::transform(extensao.begin(), extensao.end(), extensao.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (extensao != ".wav") throw std::runtime_error("#audio.salvar suporta saída WAV.");
    const std::filesystem::path destino(caminho);
    if (!destino.parent_path().empty()) std::filesystem::create_directories(destino.parent_path());
    std::ofstream saida(caminho, std::ios::binary | std::ios::trunc);
    if (!saida) throw std::runtime_error("#audio.salvar não conseguiu abrir: " + caminho);
    saida.write("RIFF", 4); escrever32(saida, static_cast<std::uint32_t>(36 + dados.size())); saida.write("WAVE", 4);
    saida.write("fmt ", 4); escrever32(saida, 16); escrever16(saida, 1); escrever16(saida, canaisAudio); escrever32(saida, taxaAudio);
    const std::uint16_t bloco = canaisAudio * bytesPorAmostra();
    escrever32(saida, taxaAudio * bloco); escrever16(saida, bloco); escrever16(saida, bitsAudio);
    saida.write("data", 4); escrever32(saida, static_cast<std::uint32_t>(dados.size()));
    saida.write(reinterpret_cast<const char *>(dados.data()), static_cast<std::streamsize>(dados.size()));
    if (!saida) throw std::runtime_error("#audio.salvar falhou ao escrever: " + caminho);
}

Value WavAudio::executarMetodo(const std::string &nome, const std::vector<Value> &a)
{
    if (nome == "cortar") { ModuleUtils::quantidade(a, 2, 2, "audio.cortar"); cortar(duracaoMs(a[0], nome), duracaoMs(a[1], nome)); return Value::null(); }
    if (nome == "volume") { ModuleUtils::quantidade(a, 1, 1, "audio.volume"); volume(ModuleUtils::numero(a, 0, "audio.volume")); return Value::null(); }
    if (nome == "salvar") { ModuleUtils::quantidade(a, 1, 1, "audio.salvar"); salvar(ModuleUtils::texto(a, 0, "audio.salvar")); return Value::fromBoolean(true); }
    return NativeObject::executarMetodo(nome, a);
}

Value WavAudio::executarMetodoNomeado(const std::string &nome, const CallArguments &a)
{
    if (nome != "cortar" || !a.hasNamed()) return NativeObject::executarMetodoNomeado(nome, a);
    if (!a.positional.empty() || a.named.size() != 2 || !a.named.count("inicio") || !a.named.count("fim"))
        throw std::runtime_error("ArgumentError: audio.cortar(inicio: ..., fim: ...) exige inicio e fim.");
    cortar(duracaoMs(a.named.at("inicio"), nome), duracaoMs(a.named.at("fim"), nome));
    return Value::null();
}
