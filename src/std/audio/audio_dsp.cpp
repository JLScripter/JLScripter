#include "std/audio/audio_dsp.hpp"
#include "std/audio/pcm.hpp"
#include "std/common/module_utils.hpp"
#include <array>
#include <string_view>

namespace {
enum class Effect {
#define AUDIO_METHOD(id, ...) id,
#include "std/audio/audio_methods.def"
#undef AUDIO_METHOD
};
constexpr AudioEffect effects[] = {
#define AUDIO_METHOD(id, pt, en, lo, hi, result, ...) {pt, en, lo, hi, std::string_view(result)=="null"},
#include "std/audio/audio_methods.def"
#undef AUDIO_METHOD
};
}
const AudioEffect *audioEffect(const std::string &name) {
    for (const auto &effect : effects)
        if (name == effect.name || name == effect.alias) return &effect;
    return nullptr;
}
Value processPcm(const AudioEffect &method, std::vector<unsigned char> &data,
                 const AudioPcmFormat &format, const std::vector<Value> &args) {
    ModuleUtils::quantidade(args,method.minArgs,method.maxArgs,method.name);
    const auto op=static_cast<Effect>(&method - effects);
    const unsigned width=format.bitsPerSample/8;
    if (op==Effect::reverse) {
        const auto stride=format.blockAlign();
        for (size_t a=0, b=data.size(); a<b; a+=stride) {
            b-=stride;
            if (a>=b) break;
            std::swap_ranges(data.begin()+a,data.begin()+a+stride,data.begin()+b);
        }
        return Value::null();
    }
    double value=0;
    if (!args.empty()) value=ModuleUtils::numero(args,0,method.name);
    else if (op==Effect::compress) value=-12;
    else if (op==Effect::gate) value=-50;
    else if (op==Effect::limit) value=-1;
    const bool filter=op==Effect::lowpass || op==Effect::highpass;
    if (!std::isfinite(value) || (filter ? value<=0 || value>=format.sampleRate*0.5 :
                                  value < -120 || value > (op==Effect::gain ? 48 : 0)))
        throw std::runtime_error("ArgumentError: parametro de audio fora do intervalo.");
    double amplitude=filter ? 1.0 : std::pow(10.,value/20.);
    if (op==Effect::peak || op==Effect::normalize || op==Effect::rms) {
        double peak=0, sum=0;
        for (size_t i=0; i<data.size(); i+=width) {
            double x=pcm::read(data.data()+i,width);
            peak=std::max(peak,std::abs(x)); sum+=x*x;
        }
        if (op==Effect::peak) return Value::fromNumber(peak);
        if (op==Effect::rms) return Value::fromNumber(data.empty()?0:std::sqrt(sum/(data.size()/width)));
        if (peak==0) return Value::null();
        amplitude/=peak;
    }
    const double filterGain=filter ? -std::expm1(-2*std::acos(-1.)*value/format.sampleRate) : 0;
    std::array<double,8> low{};
    for (size_t i=0; i<data.size(); i+=width) {
        double x=pcm::read(data.data()+i,width);
        switch (op) {
        case Effect::limit: x=std::clamp(x,-amplitude,amplitude); break;
        case Effect::gate: if (std::abs(x)<amplitude) x=0; break;
        case Effect::normalize: case Effect::gain: x*=amplitude; break;
        case Effect::phase: x=-x; break;
        case Effect::compress:
            if (std::abs(x)>amplitude) x=std::copysign(amplitude*std::pow(std::abs(x)/amplitude,0.25),x);
            break;
        case Effect::lowpass: case Effect::highpass: {
            auto &last=low[(i/width)%format.channels];
            last+=filterGain*(x-last);
            x=op==Effect::lowpass?last:x-last;
            break;
        }
        default: break;
        }
        pcm::write(data.data()+i,width,x);
    }
    return Value::null();
}
