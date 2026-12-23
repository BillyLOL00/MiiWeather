#pragma once

#include <SDL2/SDL.h>

#include <cstddef>
#include <string>

enum class VoiceMood {
    Happy,
    Neutral,
    Worried
};

class MiiVoice {
public:
    MiiVoice() = default;
    ~MiiVoice();

    MiiVoice(const MiiVoice&) = delete;
    MiiVoice& operator=(const MiiVoice&) = delete;

    bool Initialize();
    void Update(const std::string& ticker, VoiceMood mood, float deltaSeconds,
                bool femaleVoice = false);
    bool IsTalking() const;
    void Stop();
    void Shutdown();

private:
    void QueueBlip(VoiceMood mood, unsigned char character);
    SDL_AudioDeviceID device_ = 0;
    std::string ticker_;
    size_t characterIndex_ = 0;
    size_t letterCount_ = 0;
    float tickTimer_ = 0.0f;
    bool femaleVoice_ = false;
    bool initialized_ = false;
};
