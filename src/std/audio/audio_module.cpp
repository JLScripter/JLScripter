#include "std/audio/audio_module.hpp"

#include "std/audio/wav_audio.hpp"
#include "std/common/module_utils.hpp"
#include "runtime/core/module.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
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
    auto abrir = [](const std::vector<Value> &a)
    {
        ModuleUtils::quantidade(a, 1, 1, "audio.abrir/open");
        const std::string caminho = ModuleUtils::texto(a, 0, "audio.abrir/open");
        std::string extensao = std::filesystem::u8path(caminho).extension().u8string();
        std::transform(extensao.begin(), extensao.end(), extensao.begin(), [](unsigned char c)
                       { return static_cast<char>(std::tolower(c)); });
        if (extensao != ".wav")
            throw std::runtime_error("AudioUnsupportedError: #audio suporta reproducao somente de WAV PCM; MP3/AAC exigem decoder real.");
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
    modulo->definirNativo(std::move(spec), [](const std::vector<Value> &args)
                          {
        if (!args[0].bytes) throw JLRuntimeError(JLErrorCode::INTERNAL, "Buffer de audio invalido.", "audio.fromBytes");
        return Value::fromNative(std::make_shared<WavAudio>(args[0].bytes->data())); });
    for (const auto &shape : {"senoidal", "quadrada", "triangular", "serra"}) {
        modulo->definirNativo(shape, [wave = std::string(shape)](const std::vector<Value> &args) {
            ModuleUtils::quantidade(args, 2, 3, "audio."+wave);
            const double hz=ModuleUtils::numero(args,0,wave);
            const double seconds=args[1].tipo==ValueType::DURATION ? args[1].duracaoMs/1000.0 : ModuleUtils::numero(args,1,wave);
            const double rate=args.size()==3 ? ModuleUtils::numero(args,2,wave) : 44100;
            if (!std::isfinite(rate) || std::floor(rate)!=rate || rate<1000 || rate>192000 ||
                !std::isfinite(hz) || hz<=0 || hz>=rate/2 || !std::isfinite(seconds) ||
                seconds<=0 || seconds>120 || seconds*rate<1)
                throw std::runtime_error("ArgumentError: frequencia, duracao ou sample rate fora do intervalo.");
            auto sound=std::make_shared<WavAudio>(static_cast<unsigned>(rate),1,std::llround(seconds*rate));
            const double tau=2*std::acos(-1.);
            for (std::uint64_t i=0; i<sound->frames(); ++i) {
                const double phase=std::fmod(i*hz/rate,1.);
                double amplitude;
                if (wave=="senoidal") amplitude=std::sin(tau*phase);
                else if (wave=="quadrada") amplitude=phase<0.5 ? 1. : -1.;
                else if (wave=="triangular") amplitude=1.-4.*std::abs(phase-0.5);
                else amplitude=2.*phase-1.;
                sound->setSample(i,0,amplitude*0.5);
            }
            return Value::fromNative(sound);
        });
    }
    modulo->definirAliasNativo("sine","senoidal");
    modulo->definirAliasNativo("square","quadrada");
    modulo->definirAliasNativo("triangle","triangular");
    modulo->definirAliasNativo("saw","serra");
    return modulo;
}
