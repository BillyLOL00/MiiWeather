#pragma once
#include <SDL2/SDL.h>
#include <SDL2/SDL_mixer.h>
#include <cmath>
#include <cstdlib>
#include <cctype>
#include <string>

struct FormantPair {
    double f1;
    double f2;
};

inline FormantPair GetVowelFormants(char v) {
    switch (v) {
        case 'a': return { 730.0, 1090.0 };
        case 'e': return { 530.0, 1840.0 };
        case 'i': return { 270.0, 2290.0 };
        case 'o': return { 570.0,  840.0 };
        case 'u': return { 300.0,  870.0 };
        default:  return { 500.0, 1500.0 };
    }
}

inline Mix_Chunk* SynthesizeMiiSyllable(double pitchHz, char vowel, bool hasConsonant, int durationMs = 64) {
    const int sampleRate = 22050;
    int numSamples = (sampleRate * durationMs) / 1000;
    Uint32 byteLen = numSamples * sizeof(Sint16);

    Uint8* buffer = static_cast<Uint8*>(SDL_malloc(byteLen));
    Sint16* samples = reinterpret_cast<Sint16*>(buffer);

    FormantPair formants = GetVowelFormants(vowel);
    double formantScale = 0.85 + (pitchHz / 220.0) * 0.25;
    double f1 = formants.f1 * formantScale;
    double f2 = formants.f2 * formantScale;

    for (int i = 0; i < numSamples; i++) {
        double t = static_cast<double>(i) / sampleRate;
        double progress = static_cast<double>(i) / numSamples;

        double env = 1.0;
        if (progress < 0.15) env = progress / 0.15;
        else if (progress > 0.75) env = (1.0 - progress) / 0.25;

        double glottal = 0.0;
        for (int h = 1; h <= 6; h++) {
            glottal += (1.0 / h) * std::sin(2.0 * M_PI * (pitchHz * h) * t);
        }

        double vocal = 0.55 * std::sin(2.0 * M_PI * f1 * t) * (0.6 + 0.4 * glottal)
                     + 0.35 * std::sin(2.0 * M_PI * f2 * t) * (0.6 + 0.4 * glottal)
                     + 0.20 * glottal;

        if (hasConsonant && progress < 0.18) {
            double noise = ((std::rand() % 2000) / 1000.0) - 1.0;
            vocal = vocal * 0.4 + noise * 0.45 * (1.0 - progress / 0.18);
        }

        double out = vocal * env * 11000.0;
        if (out > 32000.0) out = 32000.0;
        if (out < -32000.0) out = -32000.0;
        samples[i] = static_cast<Sint16>(out);
    }

    Mix_Chunk* chunk = static_cast<Mix_Chunk*>(SDL_malloc(sizeof(Mix_Chunk)));
    chunk->allocated = 1;
    chunk->abuf = buffer;
    chunk->alen = byteLen;
    chunk->volume = MIX_MAX_VOLUME;
    return chunk;
}

class MiiGibberishSpeaker {
public:
    void StartSpeaking(const std::string& text, uint8_t miiHeight, uint8_t miiBuild,
                       bool isFemale) {
        Stop();
        queueText_ = text;
        cursor_ = 0;
        const double heightOffset = (static_cast<double>(miiHeight) - 64.0) * 0.22;
        basePitch_ = (isFemale ? 235.0 : 155.0) + heightOffset;
        syllableMs_ = (isFemale ? 56 : 66) + (miiBuild * 10) / 127;
        pauseTicksRemaining_ = 0;
        activeChannel_ = -1;
        speaking_ = true;
    }

    void Stop() {
        if (activeChannel_ != -1 && Mix_Playing(activeChannel_)) {
            Mix_HaltChannel(activeChannel_);
        }
        if (currentChunk_) {
            Mix_FreeChunk(currentChunk_);
            currentChunk_ = nullptr;
        }
        activeChannel_ = -1;
        speaking_ = false;
        mouthOpen_ = false;
    }

    void Update() {
        if (!speaking_) {
            mouthOpen_ = false;
            return;
        }

        if (activeChannel_ != -1) {
            if (Mix_Playing(activeChannel_)) {
                mouthOpen_ = true;
                return;
            }
            Mix_FreeChunk(currentChunk_);
            currentChunk_ = nullptr;
            activeChannel_ = -1;
            mouthOpen_ = false;
        }

        if (pauseTicksRemaining_ > 0) {
            pauseTicksRemaining_--;
            mouthOpen_ = false;
            return;
        }

        const char vowels[5] = { 'a', 'e', 'i', 'o', 'u' };

        while (cursor_ < queueText_.size()) {
            char c = std::tolower(static_cast<unsigned char>(queueText_[cursor_]));

            if (c == ' ' || c == ',') {
                cursor_++;
                pauseTicksRemaining_ = 3;
                return;
            }
            if (c == '.' || c == '!' || c == '?') {
                cursor_++;
                pauseTicksRemaining_ = 11;
                return;
            }
            if (!std::isalpha(static_cast<unsigned char>(c))) {
                cursor_++;
                continue;
            }

            bool hasConsonant = !(c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u');
            char chosenVowel = 'a';

            for (size_t k = 0; k < 3 && (cursor_ + k) < queueText_.size(); k++) {
                char look = std::tolower(static_cast<unsigned char>(queueText_[cursor_ + k]));
                if (look == 'a' || look == 'e' || look == 'i' || look == 'o' || look == 'u') {
                    chosenVowel = look;
                    break;
                }
                if (k == 0) {
                    chosenVowel = vowels[(look - 'a') % 5];
                }
            }

            double inflection = 1.0;
            if (cursor_ + 3 < queueText_.size() && queueText_[cursor_ + 3] == '?') inflection = 1.18;
            else if (cursor_ + 3 < queueText_.size() && queueText_[cursor_ + 3] == '.') inflection = 0.90;

            double jitter = 0.94 + ((std::rand() % 13) / 100.0);
            currentChunk_ = SynthesizeMiiSyllable(basePitch_ * inflection * jitter, chosenVowel, hasConsonant, syllableMs_);
            activeChannel_ = Mix_PlayChannel(-1, currentChunk_, 0);
            mouthOpen_ = true;

            cursor_ += (cursor_ + 2 < queueText_.size() && std::isalpha(static_cast<unsigned char>(queueText_[cursor_ + 2]))) ? 3 : 2;
            return;
        }

        speaking_ = false;
        mouthOpen_ = false;
    }

    bool IsSpeaking() const { return speaking_; }
    bool IsMouthOpen() const { return mouthOpen_; }

private:
    std::string queueText_;
    size_t cursor_ = 0;
    double basePitch_ = 190.0;
    int syllableMs_ = 64;
    int pauseTicksRemaining_ = 0;
    int activeChannel_ = -1;
    Mix_Chunk* currentChunk_ = nullptr;
    bool speaking_ = false;
    bool mouthOpen_ = false;
};
