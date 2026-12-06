#pragma once
#include <algorithm>
#include <cstdint>

// Monotonic, non-blocking presentation animation; never changes application time.
class UIPreviewTransition
{
public:
    double sample(std::uint64_t now)
    {
        if (!duration) return value;
        const double t = now <= started ? 0 : std::min(1.0, static_cast<double>(now - started) / duration);
        const double eased = 1 - (1 - t) * (1 - t) * (1 - t);
        value = from + (to - from) * eased;
        if (t >= 1) { value = to; duration = 0; }
        return value;
    }
    void target(double next, std::uint64_t now, std::uint64_t milliseconds)
    {
        sample(now); from = value; to = std::clamp(next, 0.0, 1.0); started = now;
        duration = from == to ? 0 : milliseconds;
        if (!duration) value = to;
    }
    bool active() const { return duration != 0; }
private:
    double value = 0, from = 0, to = 0;
    std::uint64_t started = 0, duration = 0;
};
