#pragma once
#include "std/audio/backend/audio_backend.hpp"
#include <vector>

struct AudioEqBand
{
    double frequency;
    double gain;
    double q = 1.0;
};

// Offline PCM editing. Each channel has independent filter history.
void equalizePcm(std::vector<unsigned char>& pcm, const AudioPcmFormat& format,
                 const std::vector<AudioEqBand>& bands);
