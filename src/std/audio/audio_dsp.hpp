#pragma once
#include "runtime/core/value.hpp"
#include "std/audio/backend/audio_backend.hpp"
struct AudioEffect {
    const char *name, *alias;
    unsigned minArgs, maxArgs;
    bool transforms;
};
const AudioEffect *audioEffect(const std::string &name);
Value processPcm(const AudioEffect &method, std::vector<unsigned char> &data,
                 const AudioPcmFormat &format, const std::vector<Value> &args);
