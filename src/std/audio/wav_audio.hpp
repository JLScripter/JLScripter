#pragma once

#include "runtime/core/native_object.hpp"
#include "runtime/core/value.hpp"
#include "std/audio/backend/audio_backend.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include <iosfwd>

struct CallArguments;

class WavAudio final : public NativeObject
{
public:
    explicit WavAudio(const std::string &caminho);
    explicit WavAudio(const std::vector<std::uint8_t> &encoded);
    WavAudio(unsigned rate, unsigned channels, std::size_t frames);
    int rootPitch() const { return rootNote; }
    unsigned sampleRate() const { return taxaAudio; }
    unsigned channels() const { return canaisAudio; }
    std::uint64_t frames() const { return quadros(); }
    double sample(std::uint64_t frame, unsigned channel) const;
    void setSample(std::uint64_t frame, unsigned channel, double value);
    static bool musicalStage(const std::string &name);
    ~WavAudio() override = default;
    bool possuiPropriedade(const std::string &nome) const override;
    Value obterPropriedade(const std::string &nome) const override;
    bool possuiMetodo(const std::string &nome) const override;
    Value executarMetodo(const std::string &nome, const std::vector<Value> &argumentos) override;
    Value executarMetodoNomeado(const std::string &nome, const CallArguments &argumentos) override;

private:
    int rootNote = 60;
    std::uint16_t canaisAudio = 0;
    std::uint32_t taxaAudio = 0;
    std::uint16_t bitsAudio = 0;
    std::vector<unsigned char> dados;
    std::unique_ptr<AudioBackend> backend;

    std::uint16_t bytesPorAmostra() const;
    std::uint64_t quadros() const;
    void cortar(std::int64_t inicioMs, std::int64_t fimMs);
    void volume(double percentual);
    void salvar(const std::string &caminho) const;
    void carregar(std::istream &entrada);
    void escreverWav(std::ostream &saida) const;
    void tocar();
    std::string estado(bool portugues) const;
};
