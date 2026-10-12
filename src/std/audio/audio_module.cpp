#include "std/audio/audio_module.hpp"

#include "std/audio/wav_audio.hpp"
#include "std/common/module_utils.hpp"
#include "runtime/core/module.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <memory>
#include <stdexcept>

Module *AudioModule::criar()
{
    auto *modulo = new Module("audio");
    FunctionSpec open;
    open.name = "abrir";
    open.aliases = {"open"};
    open.parameters = {ParameterSpec("path", {ValueType::STRING})};
    open.parameters[0].aliases = {"caminho"};
    open.returns.types = {ValueType::NATIVE_OBJECT};
    open.documentation = "Abre WAV PCM real; aceita path/caminho, sem converter formatos comprimidos.";
    auto abrir = [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "audio.abrir/open");
        const std::string caminho = ModuleUtils::texto(a, 0, "audio.abrir/open");
        std::string extensao = std::filesystem::path(caminho).extension().string();
        std::transform(extensao.begin(), extensao.end(), extensao.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (extensao != ".wav") throw std::runtime_error("AudioUnsupportedError: #audio suporta reproducao somente de WAV PCM; MP3/AAC exigem decoder real.");
        return Value::fromNative(std::make_shared<WavAudio>(caminho));
    };
    modulo->definirNativo(std::move(open), abrir);
    FunctionSpec spec;
    spec.name = "fromBytes";
    spec.aliases = {"deBytes"};
    spec.parameters = {ParameterSpec("data", {ValueType::BYTES})};
    spec.parameters[0].aliases = {"dados"};
    spec.returns.types = {ValueType::NATIVE_OBJECT};
    spec.documentation = "Decodifica WAV PCM diretamente de BYTES, sem arquivo intermediario.";
    modulo->definirNativo(std::move(spec), [](const std::vector<Value>& args) {
        if (!args[0].bytes) throw JLRuntimeError(JLErrorCode::INTERNAL, "Buffer de audio invalido.", "audio.fromBytes");
        return Value::fromNative(std::make_shared<WavAudio>(args[0].bytes->data()));
    });
    return modulo;
}
