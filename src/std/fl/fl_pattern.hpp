#pragma once
#include "std/audio/wav_audio.hpp"
#include <functional>

class FlNote final : public NativeObject {
public:
    FlNote(std::shared_ptr<WavAudio> sample, unsigned step, int pitch);
    bool possuiMetodo(const std::string &name) const override;
    Value executarMetodo(const std::string &name, const std::vector<Value> &args) override;
    std::shared_ptr<WavAudio> sample;
    unsigned step;
    int pitch, root;
    double volume = 1, pan = 0;
};
class FlPattern final : public NativeObject {
public:
    FlPattern(unsigned steps, std::function<bool()> audioImported);
    bool possuiMetodo(const std::string &name) const override;
    Value executarMetodo(const std::string &name, const std::vector<Value> &args) override;
    std::shared_ptr<WavAudio> render(double bpm) const;
    static unsigned stepCount(const Value &value);
private:
    unsigned steps;
    std::vector<std::shared_ptr<FlNote>> notes;
    std::function<bool()> audioImported;
};
