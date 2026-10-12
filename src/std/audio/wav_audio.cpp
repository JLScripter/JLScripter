#include "std/audio/wav_audio.hpp"

#include "std/common/module_utils.hpp"
#include "runtime/core/call_arguments.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <sstream>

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
    {
        const long double milliseconds = std::round(static_cast<long double>(valor.numero) * 1000.0L);
        if (milliseconds < 9223372036854775808.0L)
            return static_cast<std::int64_t>(milliseconds);
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "Duracao de audio excede o limite suportado.", "audio." + nome);
    }
    throw std::runtime_error("ArgumentError: #audio." + nome + " exige duração, como 10 segundos.");
}

FunctionSpec metodoAudio(const std::string &nome)
{
    FunctionSpec spec;
    spec.name = nome;
    spec.qualifiedName = "audio." + nome;
    if (nome == "cortar" || nome == "cut")
    {
        spec.parameters = {ParameterSpec("start", {ValueType::DURATION, ValueType::NUMBER}),
                           ParameterSpec("end", {ValueType::DURATION, ValueType::NUMBER})};
        spec.parameters[0].aliases = {"inicio"};
        spec.parameters[1].aliases = {"fim"};
        spec.parameters[0].minimum = 0;
        spec.parameters[1].minimum = 0;
    }
    else if (nome == "volume")
    {
        spec.parameters = {ParameterSpec("percent", {ValueType::NUMBER})};
        spec.parameters[0].aliases = {"percentual"};
        spec.parameters[0].minimum = 0;
        spec.parameters[0].maximum = 400;
    }
    else if (nome == "salvar" || nome == "save")
    {
        spec.parameters = {ParameterSpec("path", {ValueType::STRING})};
        spec.parameters[0].aliases = {"caminho"};
    }
    return spec;
}
}

WavAudio::WavAudio(const std::string &caminho)
    : NativeObject("audio.wav"), backend(createAudioBackend())
{
    std::ifstream entrada(caminho, std::ios::binary);
    if (!entrada) throw std::runtime_error("AudioFileError: arquivo não encontrado: " + caminho + ".");
    carregar(entrada);
}

WavAudio::WavAudio(const std::vector<std::uint8_t>& encoded)
    : NativeObject("audio.wav"), backend(createAudioBackend())
{
    if (encoded.size() > 512U * 1024U * 1024U + 65536U)
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "WAV binario excede o limite de memoria.", "audio.fromBytes", "data");
    std::istringstream input(std::string(encoded.begin(), encoded.end()), std::ios::binary | std::ios::in);
    carregar(input);
}

void WavAudio::carregar(std::istream& entrada)
{
    entrada.seekg(0, std::ios::end);
    const std::streamoff tamanhoArquivo = entrada.tellg();
    entrada.seekg(0, std::ios::beg);
    if (tamanhoArquivo < 44) throw std::runtime_error("AudioFileError: WAV menor que o cabeçalho PCM mínimo.");
    char id[4]; entrada.read(id, 4);
    if (!entrada || std::memcmp(id, "RIFF", 4) != 0) throw std::runtime_error("AudioFileError: arquivo não é RIFF/WAV.");
    const std::uint32_t tamanhoRiff = ler32(entrada);
    if (static_cast<std::uint64_t>(tamanhoRiff) + 8 > static_cast<std::uint64_t>(tamanhoArquivo))
        throw std::runtime_error("AudioFileError: tamanho RIFF excede o arquivo disponível.");
    entrada.read(id, 4);
    if (!entrada || std::memcmp(id, "WAVE", 4) != 0) throw std::runtime_error("AudioFileError: formato WAVE ausente.");
    bool temFormato = false, temDados = false;
    while (entrada && (!temFormato || !temDados))
    {
        entrada.read(id, 4); if (!entrada) break;
        const std::uint32_t tamanho = ler32(entrada);
        const auto payloadStart = entrada.tellg();
        if (payloadStart < 0 || static_cast<std::uint64_t>(payloadStart) + tamanho + (tamanho & 1U) > static_cast<std::uint64_t>(tamanhoRiff) + 8)
            throw std::runtime_error("AudioFileError: chunk WAV excede o limite RIFF.");
        if (std::memcmp(id, "fmt ", 4) == 0)
        {
            if (tamanho < 16) throw std::runtime_error("#audio.abrir: chunk fmt inválido.");
            const std::uint16_t formato = ler16(entrada);
            canaisAudio = ler16(entrada); taxaAudio = ler32(entrada);
            const std::uint32_t bytesPorSegundo = ler32(entrada);
            const std::uint16_t alinhamento = ler16(entrada);
            bitsAudio = ler16(entrada);
            if (tamanho > 16) entrada.seekg(tamanho - 16, std::ios::cur);
            if (formato != 1 || (bitsAudio != 8 && bitsAudio != 16 && bitsAudio != 24 && bitsAudio != 32))
                throw std::runtime_error("#audio.abrir suporta WAV PCM de 8, 16, 24 ou 32 bits.");
            if (canaisAudio == 0 || canaisAudio > 8 || taxaAudio < 1000 || taxaAudio > 384000)
                throw std::runtime_error("AudioFileError: canais ou sample rate PCM inválidos.");
            const std::uint16_t alinhamentoEsperado = static_cast<std::uint16_t>(canaisAudio * (bitsAudio / 8));
            if (alinhamento != alinhamentoEsperado || bytesPorSegundo != taxaAudio * alinhamentoEsperado)
                throw std::runtime_error("AudioFileError: block align ou byte rate não corresponde ao formato PCM.");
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
bool WavAudio::possuiPropriedade(const std::string &nome) const
{
    return nome == "duracao" || nome == "duration" || nome == "canais" || nome == "channels" ||
           nome == "bitsPorAmostra" || nome == "bitsPerSample" ||
           nome == "taxa" || nome == "sampleRate" || nome == "posicao" || nome == "position" ||
           nome == "estado" || nome == "state" || nome == "carregado" || nome == "loaded" ||
           nome == "backendInicializado" || nome == "backendInitialized" ||
           nome == "dispositivoInicializado" || nome == "deviceInitialized" ||
           nome == "quadrosEnviados" || nome == "framesSubmitted";
}
Value WavAudio::obterPropriedade(const std::string &nome) const
{
    if (nome == "duracao" || nome == "duration") return Value::fromDuration(static_cast<std::int64_t>(quadros() * 1000 / taxaAudio));
    if (nome == "canais" || nome == "channels") return Value::fromNumber(canaisAudio);
    if (nome == "bitsPorAmostra" || nome == "bitsPerSample") return Value::fromNumber(bitsAudio);
    if (nome == "taxa" || nome == "sampleRate") return Value::fromNumber(taxaAudio);
    if (nome == "posicao" || nome == "position")
        return Value::fromDuration(static_cast<std::int64_t>(backend->positionFrames() * 1000 / taxaAudio));
    if (nome == "estado") return Value::fromString(estado(true));
    if (nome == "state") return Value::fromString(estado(false));
    if (nome == "carregado" || nome == "loaded") return Value::fromBoolean(true);
    if (nome == "backendInicializado" || nome == "backendInitialized") return Value::fromBoolean(backend && backend->available());
    if (nome == "dispositivoInicializado" || nome == "deviceInitialized") return Value::fromBoolean(backend->deviceInitialized());
    if (nome == "quadrosEnviados" || nome == "framesSubmitted") return Value::fromNumber(static_cast<double>(backend->framesSubmitted()));
    return NativeObject::obterPropriedade(nome);
}
bool WavAudio::possuiMetodo(const std::string &nome) const
{
    return nome == "cortar" || nome == "cut" || nome == "volume" || nome == "salvar" || nome == "save" ||
           nome == "tocar" || nome == "play" || nome == "pausar" || nome == "pause" ||
           nome == "continuar" || nome == "resume" || nome == "parar" || nome == "stop" ||
           nome == "toBytes" || nome == "paraBytes";
}

void WavAudio::tocar()
{
    backend->play(AudioPcmFormat{canaisAudio, taxaAudio, bitsAudio}, dados);
}

std::string WavAudio::estado(bool portugues) const
{
    switch (backend->state())
    {
    case AudioPlaybackState::Playing: return portugues ? "tocando" : "playing";
    case AudioPlaybackState::Paused: return portugues ? "pausado" : "paused";
    case AudioPlaybackState::Completed: return portugues ? "concluido" : "completed";
    default: return portugues ? "parado" : "stopped";
    }
}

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
    escreverWav(saida);
    saida.close();
    if (!saida) throw std::runtime_error("#audio.salvar falhou ao escrever: " + caminho);
}

void WavAudio::escreverWav(std::ostream& saida) const
{
    const auto padding = dados.size() & 1U;
    saida.write("RIFF", 4); escrever32(saida, static_cast<std::uint32_t>(36 + dados.size() + padding)); saida.write("WAVE", 4);
    saida.write("fmt ", 4); escrever32(saida, 16); escrever16(saida, 1); escrever16(saida, canaisAudio); escrever32(saida, taxaAudio);
    const std::uint16_t bloco = canaisAudio * bytesPorAmostra();
    escrever32(saida, taxaAudio * bloco); escrever16(saida, bloco); escrever16(saida, bitsAudio);
    saida.write("data", 4); escrever32(saida, static_cast<std::uint32_t>(dados.size()));
    saida.write(reinterpret_cast<const char *>(dados.data()), static_cast<std::streamsize>(dados.size()));
    if (padding) saida.put('\0');
    if (!saida) throw JLRuntimeError(JLErrorCode::AUDIO, "Falha ao serializar WAV PCM.", "audio.toBytes");
}

Value WavAudio::executarMetodo(const std::string &nome, const std::vector<Value> &a)
{
    if (nome == "toBytes" || nome == "paraBytes")
    {
        ModuleUtils::quantidade(a, 0, 0, "audio." + nome);
        std::ostringstream output(std::ios::binary | std::ios::out);
        escreverWav(output);
        const auto encoded = output.str();
        return Value::fromBytes(std::vector<std::uint8_t>(encoded.begin(), encoded.end()));
    }
    if (nome == "cortar" || nome == "cut") { ModuleUtils::quantidade(a, 2, 2, "audio.cortar/cut"); cortar(duracaoMs(a[0], nome), duracaoMs(a[1], nome)); return Value::null(); }
    if (nome == "volume") { ModuleUtils::quantidade(a, 1, 1, "audio.volume"); volume(ModuleUtils::numero(a, 0, "audio.volume")); return Value::null(); }
    if (nome == "salvar" || nome == "save") { ModuleUtils::quantidade(a, 1, 1, "audio.salvar/save"); salvar(ModuleUtils::texto(a, 0, "audio.salvar/save")); return Value::fromBoolean(true); }
    if (nome == "tocar" || nome == "play") { ModuleUtils::quantidade(a, 0, 0, "audio.tocar/play"); tocar(); return Value::fromBoolean(true); }
    if (nome == "pausar" || nome == "pause") { ModuleUtils::quantidade(a, 0, 0, "audio.pausar/pause"); backend->pause(); return Value::null(); }
    if (nome == "continuar" || nome == "resume") { ModuleUtils::quantidade(a, 0, 0, "audio.continuar/resume"); backend->resume(); return Value::null(); }
    if (nome == "parar" || nome == "stop") { ModuleUtils::quantidade(a, 0, 0, "audio.parar/stop"); backend->stop(); return Value::null(); }
    return NativeObject::executarMetodo(nome, a);
}

Value WavAudio::executarMetodoNomeado(const std::string &nome, const CallArguments &a)
{
    if (!possuiMetodo(nome)) return NativeObject::executarMetodoNomeado(nome, a);
    return executarMetodo(nome, metodoAudio(nome).bind(a));
}
