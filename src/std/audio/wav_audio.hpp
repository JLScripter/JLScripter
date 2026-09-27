#pragma once

#include "../../runtime/native_object.hpp"
#include "../../runtime/value.hpp"
#include "backend/audio_backend.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct CallArguments;

class WavAudio final : public NativeObject
{
public:
    explicit WavAudio(const std::string &caminho);
    ~WavAudio() override = default;
    bool possuiPropriedade(const std::string &nome) const override;
    Value obterPropriedade(const std::string &nome) const override;
    bool possuiMetodo(const std::string &nome) const override;
    Value executarMetodo(const std::string &nome, const std::vector<Value> &argumentos) override;
    Value executarMetodoNomeado(const std::string &nome, const CallArguments &argumentos) override;

private:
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
    void tocar();
    std::string estado(bool portugues) const;
};
