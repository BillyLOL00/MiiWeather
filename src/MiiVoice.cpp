#include "MiiVoice.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace {
constexpr int kSampleRate = 48000;
constexpr size_t kBlipSamples = 2640;
constexpr float kPi = 3.14159265358979323846f;

float Formant(float frequency, float center, float width) {
    const float distance = (frequency - center) / width;
    return std::exp(-0.5f * distance * distance);
}
}

MiiVoice::~MiiVoice() {
    Shutdown();
}

bool MiiVoice::Initialize() {
    if (initialized_) return true;

    SDL_AudioSpec desired = {};
    desired.freq = kSampleRate;
    desired.format = AUDIO_S16SYS;
    desired.channels = 1;
    desired.samples = 1024;
    device_ = SDL_OpenAudioDevice(nullptr, 0, &desired, nullptr, 0);
    if (!device_) return false;

    SDL_PauseAudioDevice(device_, 0);
    initialized_ = true;
    return true;
}

void MiiVoice::Update(const std::string& ticker, VoiceMood mood, float deltaSeconds,
                      bool femaleVoice) {
    if (!initialized_ || ticker.empty()) return;
    femaleVoice_ = femaleVoice;
    if (ticker != ticker_) {
        ticker_ = ticker;
        characterIndex_ = 0;
        letterCount_ = 0;
        tickTimer_ = 0.0f;
        SDL_ClearQueuedAudio(device_);
    }

    tickTimer_ += std::max(0.0f, deltaSeconds);
    while (tickTimer_ >= 0.12f) {
        tickTimer_ -= 0.12f;
        if (characterIndex_ >= ticker_.size()) {
            ticker_.clear();
            break;
        }

        const unsigned char character =
            static_cast<unsigned char>(ticker_[characterIndex_++]);
        if ((character >= 'A' && character <= 'Z') ||
            (character >= 'a' && character <= 'z')) {
            ++letterCount_;
            if (letterCount_ % 2 == 0) QueueBlip(mood, character);
        }
    }
}

bool MiiVoice::IsTalking() const {
    return initialized_ && SDL_GetQueuedAudioSize(device_) > 0;
}

void MiiVoice::Stop() {
    if (device_) SDL_ClearQueuedAudio(device_);
    ticker_.clear();
    characterIndex_ = 0;
    letterCount_ = 0;
    tickTimer_ = 0.0f;
}

void MiiVoice::Shutdown() {
    Stop();
    if (device_) {
        SDL_CloseAudioDevice(device_);
        device_ = 0;
    }
    initialized_ = false;
}

void MiiVoice::QueueBlip(VoiceMood mood, unsigned char character) {
    const float moodPitch = mood == VoiceMood::Happy ? 1.2f
        : mood == VoiceMood::Worried ? 0.82f : 1.0f;
    const float genderPitch = femaleVoice_ ? 1.16f : 0.88f;
    const float letterPitch = 0.94f + static_cast<float>(character % 12) * 0.012f;
    const float pitch = 235.0f * moodPitch * genderPitch * letterPitch;
    std::vector<int16_t> samples(kBlipSamples);

    for (size_t i = 0; i < samples.size(); ++i) {
        const float t = static_cast<float>(i) / kSampleRate;
        const float progress = static_cast<float>(i) / samples.size();
        const float glide = 1.0f + (0.24f * std::sin(progress * kPi)) *
            (mood == VoiceMood::Worried ? -1.0f : 1.0f);
        const float fundamental = pitch * glide;
        float signal = 0.0f;
        float weight = 0.0f;
        for (int harmonic = 1; harmonic <= 12; ++harmonic) {
            const float frequency = fundamental * harmonic;
            const float formant = 0.72f * Formant(frequency, 780.0f, 330.0f) +
                0.5f * Formant(frequency, 1280.0f, 480.0f);
            const float amplitude = formant / harmonic;
            signal += amplitude * std::sin(2.0f * kPi * frequency * t);
            weight += amplitude;
        }
        const float attack = std::min(1.0f, progress * 14.0f);
        const float release = std::min(1.0f, (1.0f - progress) * 10.0f);
        const float envelope = attack * release;
        const float normalized = weight > 0.0f ? signal / weight : 0.0f;
        samples[i] = static_cast<int16_t>(
            std::clamp(normalized * envelope * 7200.0f, -32767.0f, 32767.0f));
    }

    SDL_QueueAudio(device_, samples.data(),
                   static_cast<Uint32>(samples.size() * sizeof(samples[0])));
}
