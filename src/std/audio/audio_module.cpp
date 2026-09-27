#include "audio_module.hpp"

#include "wav_audio.hpp"
#include "../common/module_utils.hpp"
#include "../../runtime/module.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <memory>
#include <stdexcept>

Module *AudioModule::criar()
{
    auto *modulo = new Module("audio");
    auto abrir = [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "audio.abrir/open");
        const std::string caminho = ModuleUtils::texto(a, 0, "audio.abrir/open");
        std::string extensao = std::filesystem::path(caminho).extension().string();
        std::transform(extensao.begin(), extensao.end(), extensao.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (extensao != ".wav") throw std::runtime_error("AudioUnsupportedError: #audio suporta reproducao somente de WAV PCM; MP3/AAC exigem decoder real.");
        return Value::fromNative(std::make_shared<WavAudio>(caminho));
    };
    modulo->definirNativo("abrir", abrir);
    modulo->definirNativo("open", abrir);
    return modulo;
}
