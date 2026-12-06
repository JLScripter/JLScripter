#include "std/audio/backend/audio_backend.hpp"

#include <algorithm>
#include <atomic>
#include <limits>
#include <stdexcept>
#include <string>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>

namespace
{
    std::string waveError(const std::string &operation, MMRESULT code)
    {
        wchar_t message[MAXERRORLENGTH]{};
        if (waveOutGetErrorTextW(code, message, MAXERRORLENGTH) != MMSYSERR_NOERROR)
            return "AudioError: " + operation + " falhou (codigo " + std::to_string(code) + ").";
        const int size = WideCharToMultiByte(CP_UTF8, 0, message, -1, nullptr, 0, nullptr, nullptr);
        std::string text(size > 0 ? static_cast<size_t>(size) : 0, '\0');
        if (size > 1)
        {
            WideCharToMultiByte(CP_UTF8, 0, message, -1, text.data(), size, nullptr, nullptr);
            text.pop_back();
        }
        return "AudioError: " + operation + " falhou: " + text + ".";
    }

    class WindowsAudioBackend final : public AudioBackend
    {
    public:
        WindowsAudioBackend()
        {
            completionEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
            if (!completionEvent)
                throw std::runtime_error("AudioError: nao foi possivel criar o evento de reproducao do Windows.");
        }

        ~WindowsAudioBackend() override
        {
            try
            {
                if (state() == AudioPlaybackState::Playing)
                    waitUntilFinished();
                else if (state() == AudioPlaybackState::Paused)
                    stop();
                closeDevice(false);
            }
            catch (...)
            {
            }
            if (completionEvent)
                CloseHandle(completionEvent);
        }

        bool available() const override { return true; }

        void play(const AudioPcmFormat &format, const std::vector<unsigned char> &pcm) override
        {
            if (format.channels == 0 || format.sampleRate == 0 ||
                (format.bitsPerSample != 8 && format.bitsPerSample != 16 &&
                 format.bitsPerSample != 24 && format.bitsPerSample != 32))
                throw std::runtime_error("AudioError: formato PCM invalido para reproducao.");
            if (pcm.empty() || pcm.size() % format.blockAlign() != 0)
                throw std::runtime_error("AudioError: dados PCM vazios ou desalinhados.");
            if (pcm.size() > static_cast<size_t>(std::numeric_limits<DWORD>::max()))
                throw std::runtime_error("AudioError: o buffer excede o limite do backend waveOut.");

            closeDevice(true);
            buffer = pcm;
            currentFormat = format;
            ResetEvent(completionEvent);

            WAVEFORMATEX waveFormat{};
            waveFormat.wFormatTag = WAVE_FORMAT_PCM;
            waveFormat.nChannels = format.channels;
            waveFormat.nSamplesPerSec = format.sampleRate;
            waveFormat.wBitsPerSample = format.bitsPerSample;
            waveFormat.nBlockAlign = format.blockAlign();
            waveFormat.nAvgBytesPerSec = waveFormat.nSamplesPerSec * waveFormat.nBlockAlign;

            const MMRESULT opened = waveOutOpen(
                &device, WAVE_MAPPER, &waveFormat,
                reinterpret_cast<DWORD_PTR>(&WindowsAudioBackend::callback),
                reinterpret_cast<DWORD_PTR>(this), CALLBACK_FUNCTION);
            if (opened != MMSYSERR_NOERROR)
            {
                device = nullptr;
                throw std::runtime_error(waveError("inicializacao do dispositivo de audio", opened));
            }
            initialized.store(true);

            header = {};
            header.lpData = reinterpret_cast<LPSTR>(buffer.data());
            header.dwBufferLength = static_cast<DWORD>(buffer.size());
            const MMRESULT prepared = waveOutPrepareHeader(device, &header, sizeof(header));
            if (prepared != MMSYSERR_NOERROR)
            {
                closeDevice(true);
                throw std::runtime_error(waveError("preparacao do audio", prepared));
            }
            preparedHeader = true;
            submitted.store(buffer.size() / format.blockAlign());
            playbackState.store(AudioPlaybackState::Playing);
            const MMRESULT written = waveOutWrite(device, &header, sizeof(header));
            if (written != MMSYSERR_NOERROR)
            {
                playbackState.store(AudioPlaybackState::Stopped);
                closeDevice(true);
                throw std::runtime_error(waveError("envio de quadros ao dispositivo", written));
            }
        }

        void pause() override
        {
            if (state() != AudioPlaybackState::Playing)
                throw std::runtime_error("AudioError: pausar exige audio em reproducao.");
            const MMRESULT result = waveOutPause(device);
            if (result != MMSYSERR_NOERROR)
                throw std::runtime_error(waveError("pausa", result));
            playbackState.store(AudioPlaybackState::Paused);
        }

        void resume() override
        {
            if (state() != AudioPlaybackState::Paused)
                throw std::runtime_error("AudioError: continuar exige audio pausado.");
            const MMRESULT result = waveOutRestart(device);
            if (result != MMSYSERR_NOERROR)
                throw std::runtime_error(waveError("continuacao", result));
            playbackState.store(AudioPlaybackState::Playing);
        }

        void stop() override
        {
            if (!device)
            {
                playbackState.store(AudioPlaybackState::Stopped);
                return;
            }
            const MMRESULT result = waveOutReset(device);
            if (result != MMSYSERR_NOERROR)
                throw std::runtime_error(waveError("parada", result));
            playbackState.store(AudioPlaybackState::Stopped);
            SetEvent(completionEvent);
            closeDevice(false);
        }

        void waitUntilFinished() override
        {
            if (state() != AudioPlaybackState::Playing)
                return;
            const std::uint64_t milliseconds = currentFormat.sampleRate == 0
                                                   ? 30000
                                                   : (submitted.load() * 1000 / currentFormat.sampleRate) + 5000;
            const DWORD timeout = static_cast<DWORD>(std::min<std::uint64_t>(milliseconds, 24ULL * 60ULL * 60ULL * 1000ULL));
            if (WaitForSingleObject(completionEvent, timeout) != WAIT_OBJECT_0)
            {
                stop();
                throw std::runtime_error("AudioError: timeout aguardando o dispositivo concluir a reproducao.");
            }
            playbackState.store(AudioPlaybackState::Completed);
        }

        AudioPlaybackState state() const override
        {
            if (playbackState.load() == AudioPlaybackState::Playing &&
                completionEvent && WaitForSingleObject(completionEvent, 0) == WAIT_OBJECT_0)
                playbackState.store(AudioPlaybackState::Completed);
            return playbackState.load();
        }

        std::uint64_t positionFrames() const override
        {
            if (!device || currentFormat.blockAlign() == 0)
                return 0;
            MMTIME time{};
            time.wType = TIME_BYTES;
            if (waveOutGetPosition(device, &time, sizeof(time)) != MMSYSERR_NOERROR)
                return 0;
            if (time.wType == TIME_BYTES)
                return time.u.cb / currentFormat.blockAlign();
            if (time.wType == TIME_SAMPLES)
                return time.u.sample;
            return 0;
        }

        std::uint64_t framesSubmitted() const override { return submitted.load(); }
        bool deviceInitialized() const override { return initialized.load(); }

    private:
        static void CALLBACK callback(HWAVEOUT, UINT message, DWORD_PTR instance, DWORD_PTR, DWORD_PTR)
        {
            if (message != WOM_DONE || instance == 0)
                return;
            auto *self = reinterpret_cast<WindowsAudioBackend *>(instance);
            if (self->playbackState.load() != AudioPlaybackState::Stopped)
                self->playbackState.store(AudioPlaybackState::Completed);
            SetEvent(self->completionEvent);
        }

        void closeDevice(bool reset)
        {
            if (!device)
                return;
            if (reset)
                waveOutReset(device);
            if (preparedHeader)
            {
                MMRESULT result = waveOutUnprepareHeader(device, &header, sizeof(header));
                if (result == WAVERR_STILLPLAYING)
                {
                    waveOutReset(device);
                    WaitForSingleObject(completionEvent, 2000);
                    result = waveOutUnprepareHeader(device, &header, sizeof(header));
                }
                if (result != MMSYSERR_NOERROR)
                    throw std::runtime_error(waveError("liberacao do buffer", result));
                preparedHeader = false;
            }
            const MMRESULT closed = waveOutClose(device);
            device = nullptr;
            initialized.store(false);
            if (closed != MMSYSERR_NOERROR)
                throw std::runtime_error(waveError("fechamento do dispositivo", closed));
        }

        HWAVEOUT device = nullptr;
        WAVEHDR header{};
        bool preparedHeader = false;
        HANDLE completionEvent = nullptr;
        std::vector<unsigned char> buffer;
        AudioPcmFormat currentFormat;
        mutable std::atomic<AudioPlaybackState> playbackState{AudioPlaybackState::Stopped};
        std::atomic<std::uint64_t> submitted{0};
        std::atomic<bool> initialized{false};
    };
}

std::unique_ptr<AudioBackend> createAudioBackend()
{
    return std::make_unique<WindowsAudioBackend>();
}

#else

namespace
{
    class UnsupportedAudioBackend final : public AudioBackend
    {
    public:
        bool available() const override { return false; }
        void play(const AudioPcmFormat &, const std::vector<unsigned char> &) override
        {
            throw std::runtime_error("AudioError: reproducao ainda nao possui backend neste sistema operacional.");
        }
        void pause() override { throw std::runtime_error("AudioError: backend de reproducao indisponivel."); }
        void resume() override { throw std::runtime_error("AudioError: backend de reproducao indisponivel."); }
        void stop() override {}
        void waitUntilFinished() override {}
        AudioPlaybackState state() const override { return AudioPlaybackState::Stopped; }
        std::uint64_t positionFrames() const override { return 0; }
        std::uint64_t framesSubmitted() const override { return 0; }
        bool deviceInitialized() const override { return false; }
    };
}

std::unique_ptr<AudioBackend> createAudioBackend()
{
    return std::make_unique<UnsupportedAudioBackend>();
}

#endif
