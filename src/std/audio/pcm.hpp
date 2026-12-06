#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

// Normalized, signed PCM. WAV stores 8-bit samples unsigned and the rest
// little-endian two's complement. Sample indices are interleaved by channel.
namespace pcm {
inline double read(const unsigned char *data, unsigned bytes) {
    const std::int64_t half = std::int64_t{1} << (bytes*8-1);
    std::int64_t raw = 0;
    for (unsigned i=0; i<bytes; ++i) raw |= std::int64_t{data[i]} << (i*8);
    if (bytes == 1) raw -= 128;
    else if (raw & half) raw -= 2*half;
    return static_cast<double>(raw) / half;
}
inline void write(unsigned char *data, unsigned bytes, double sample) {
    const std::int64_t half = std::int64_t{1} << (bytes*8-1);
    auto value = std::clamp<std::int64_t>(std::llround(std::clamp(sample,-1.,1.)*half), -half, half-1);
    if (bytes == 1) value += 128;
    for (unsigned i=0; i<bytes; ++i) data[i] = static_cast<unsigned char>(static_cast<std::uint64_t>(value) >> (i*8));
}
}
