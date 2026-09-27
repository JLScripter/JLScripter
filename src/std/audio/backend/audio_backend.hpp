#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

enum class AudioPlaybackState
{
    Stopped,
    Playing,
    Paused,
    Completed
};

struct AudioPcmFormat
{
    std::uint16_t channels = 0;
    std::uint32_t sampleRate = 0;
    std::uint16_t bitsPerSample = 0;

    std::uint16_t blockAlign() const
    {
        return static_cast<std::uint16_t>(channels * (bitsPerSample / 8));
    }
};

class AudioBackend
{
public:
    virtual ~AudioBackend() = default;

    virtual bool available() const = 0;
    virtual void play(const AudioPcmFormat &format,
                      const std::vector<unsigned char> &pcm) = 0;
    virtual void pause() = 0;
    virtual void resume() = 0;
    virtual void stop() = 0;
    virtual void waitUntilFinished() = 0;

    virtual AudioPlaybackState state() const = 0;
    virtual std::uint64_t positionFrames() const = 0;
    virtual std::uint64_t framesSubmitted() const = 0;
    virtual bool deviceInitialized() const = 0;
};

std::unique_ptr<AudioBackend> createAudioBackend();
