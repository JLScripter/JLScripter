#include "std/audio/equalizer.hpp"
#include "std/audio/pcm.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace
{
    struct Biquad
    {
        double b0, b1, b2, a1, a2;
    };
    struct History
    {
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    };
}

void equalizePcm(std::vector<unsigned char> &pcm, const AudioPcmFormat &format,
                 const std::vector<AudioEqBand> &bands)
{
    if (!format.channels || !format.sampleRate ||
        (format.bitsPerSample != 8 && format.bitsPerSample != 16 &&
         format.bitsPerSample != 24 && format.bitsPerSample != 32) ||
        pcm.size() % (static_cast<std::size_t>(format.channels) * (format.bitsPerSample / 8)) != 0 || bands.size() > 32)
        throw std::runtime_error("ArgumentError: equalizador exige PCM valido e ate 32 bandas.");
    std::vector<Biquad> filters;
    for (const auto &band : bands)
    {
        if (!std::isfinite(band.frequency) || !std::isfinite(band.gain) || !std::isfinite(band.q) ||
            band.frequency <= 0 || band.frequency >= format.sampleRate / 2.0 ||
            band.gain < -24 || band.gain > 24 || band.q < 0.1 || band.q > 20)
            throw std::runtime_error("ArgumentError: equalizador: frequencia entre 0 e Nyquist, ganho -24..24 dB e Q 0.1..20.");
        if (band.gain == 0)
            continue;
        // RBJ peaking EQ; W3C Audio EQ Cookbook, coefficients normalized by a0.
        const double omega = 2 * std::acos(-1.0) * band.frequency / format.sampleRate;
        const double alpha = std::sin(omega) / (2 * band.q);
        const double gain = std::pow(10.0, band.gain / 40.0);
        const double a0 = 1 + alpha / gain;
        filters.push_back({(1 + alpha * gain) / a0, -2 * std::cos(omega) / a0,
                           (1 - alpha * gain) / a0, -2 * std::cos(omega) / a0,
                           (1 - alpha / gain) / a0});
    }
    if (filters.empty())
        return;
    std::vector<std::vector<History>> history(filters.size(), std::vector<History>(format.channels));
    const unsigned bytes = format.bitsPerSample / 8;
    for (std::size_t offset = 0; offset < pcm.size(); offset += bytes)
    {
        double sample = pcm::read(pcm.data()+offset,bytes);
        const auto channel = (offset / bytes) % format.channels;
        for (std::size_t i = 0; i < filters.size(); ++i)
        {
            const auto &f = filters[i];
            auto &h = history[i][channel];
            const double result = f.b0 * sample + f.b1 * h.x1 + f.b2 * h.x2 - f.a1 * h.y1 - f.a2 * h.y2;
            h.x2 = h.x1;
            h.x1 = sample;
            h.y2 = h.y1;
            h.y1 = result;
            sample = result;
        }
        pcm::write(pcm.data()+offset,bytes,sample);
    }
}
