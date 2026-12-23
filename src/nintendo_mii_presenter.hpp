#pragma once
#include <SDL2/SDL.h>
#include <nn/ffl/miidata.h>
#include <algorithm>
#include <cmath>
#include <string>

enum class WeatherType {
    Sunny,
    PartlyCloudy,
    Rainy,
    Stormy,
    Snowy
};

enum class MiiExpression {
    Neutral,
    Smile,
    Sorrow,
    Surprise,
    Blink,
    OpenMouth
};

inline WeatherType WeatherTypeFromWMO(int wmoCode) {
    if (wmoCode == 0 || wmoCode == 1) return WeatherType::Sunny;
    if (wmoCode == 2 || wmoCode == 3 || wmoCode == 45 || wmoCode == 48) return WeatherType::PartlyCloudy;
    if ((wmoCode >= 51 && wmoCode <= 67) || (wmoCode >= 80 && wmoCode <= 82)) return WeatherType::Rainy;
    if ((wmoCode >= 71 && wmoCode <= 77) || wmoCode == 85 || wmoCode == 86) return WeatherType::Snowy;
    if (wmoCode >= 95) return WeatherType::Stormy;
    return WeatherType::PartlyCloudy;
}

struct NintendoMiiPresenter {
    float time = 0.0f;
    float popTimer = 0.0f;
    bool isTalking = false;
    bool mouthOpen = false;
    WeatherType weather = WeatherType::Sunny;

    float headOffsetY = 0.0f;
    float headTiltDeg = 0.0f;
    float paperOffsetY = 0.0f;
    SDL_Color skinColor = { 248, 208, 176, 255 };
    SDL_Color shirtColor = { 215, 45, 45, 255 };
    SDL_Color hairColor = { 45, 35, 30, 255 };
    SDL_Color facialHairColor = { 45, 35, 30, 255 };
    SDL_Color glassesColor = { 42, 42, 48, 255 };
    SDL_Color eyeColor = { 35, 30, 28, 255 };
    uint8_t hairStyle = 0;
    uint8_t faceStyle = 0;
    uint8_t eyeStyle = 0;
    uint8_t eyeScale = 7;
    uint8_t eyeHeight = 58;
    uint8_t eyeDistance = 8;
    uint8_t browStyle = 0;
    uint8_t noseStyle = 0;
    uint8_t noseScale = 6;
    uint8_t mouthStyle = 0;
    uint8_t mouthScale = 7;
    uint8_t mustacheStyle = 0;
    uint8_t mustacheScale = 0;
    uint8_t mustacheHeight = 0;
    uint8_t beardStyle = 0;
    uint8_t glassesStyle = 0;
    uint8_t moleEnabled = 0;
    uint8_t moleX = 0;
    uint8_t moleY = 0;
    uint8_t moleScale = 0;

    void SetMiiAppearance(const FFLiMiiDataCore& mii) {
        static const SDL_Color skinPalette[] = {
            { 255, 218, 185, 255 }, { 255, 196, 143, 255 },
            { 247, 183, 139, 255 }, { 231, 166, 120, 255 },
            { 196, 131, 91, 255 }, { 153, 100, 66, 255 },
            { 113, 75, 53, 255 }, { 255, 224, 197, 255 }
        };
        static const SDL_Color hairPalette[] = {
            { 48, 38, 34, 255 }, { 104, 64, 45, 255 },
            { 151, 98, 58, 255 }, { 196, 143, 78, 255 },
            { 193, 111, 55, 255 }, { 104, 92, 82, 255 },
            { 222, 211, 191, 255 }, { 35, 31, 29, 255 }
        };
        static const SDL_Color shirtPalette[] = {
            { 215, 45, 45, 255 }, { 235, 115, 35, 255 },
            { 235, 200, 40, 255 }, { 125, 195, 55, 255 },
            { 40, 145, 65, 255 }, { 45, 115, 215, 255 },
            { 85, 185, 235, 255 }, { 235, 125, 175, 255 },
            { 135, 65, 185, 255 }, { 125, 75, 45, 255 },
            { 235, 235, 235, 255 }, { 45, 45, 50, 255 }
        };
        static const SDL_Color eyePalette[] = {
            { 40, 32, 30, 255 }, { 87, 54, 37, 255 },
            { 50, 96, 145, 255 }, { 54, 112, 80, 255 },
            { 100, 75, 48, 255 }, { 40, 40, 40, 255 },
            { 40, 40, 40, 255 }, { 40, 40, 40, 255 }
        };
        static const SDL_Color glassesPalette[] = {
            { 42, 42, 48, 255 }, { 161, 47, 47, 255 },
            { 48, 92, 154, 255 }, { 49, 126, 80, 255 },
            { 153, 104, 50, 255 }, { 120, 77, 150, 255 },
            { 60, 60, 60, 255 }, { 218, 218, 218, 255 }
        };

        skinColor = skinPalette[mii.face_color % 8];
        hairColor = hairPalette[mii.hair_color % 8];
        facialHairColor = hairPalette[mii.beard_color % 8];
        glassesColor = glassesPalette[mii.glass_color % 8];
        shirtColor = shirtPalette[mii.color % 12];
        eyeColor = eyePalette[mii.eye_color % 8];
        hairStyle = mii.hair_type;
        faceStyle = mii.face_style;
        eyeStyle = mii.eye_type;
        eyeScale = mii.eye_scale;
        eyeHeight = mii.eye_height;
        eyeDistance = mii.eye_distance;
        browStyle = mii.eyebrow_type;
        noseStyle = mii.nose_type;
        noseScale = mii.nose_scale;
        mouthStyle = mii.mouth_type;
        mouthScale = mii.mouth_scale;
        mustacheStyle = mii.mustache_type;
        mustacheScale = mii.mustache_scale;
        mustacheHeight = mii.mustache_height;
        beardStyle = mii.beard_type;
        glassesStyle = mii.glass_type;
        moleEnabled = mii.mole_enabled;
        moleX = mii.mole_xpos;
        moleY = mii.mole_ypos;
        moleScale = mii.mole_scale;
    }

    static float EaseOutBack(float t) {
        if (t >= 1.0f) return 1.0f;
        const float c1 = 1.70158f;
        const float c3 = c1 + 1.0f;
        return 1.0f + c3 * std::pow(t - 1.0f, 3.0f) + c1 * std::pow(t - 1.0f, 2.0f);
    }

    void OnWeatherChanged(WeatherType newWeather) {
        weather = newWeather;
        popTimer = 0.0f;
    }

    MiiExpression GetMiiExpression() const {
        if (isTalking && mouthOpen) {
            return (weather == WeatherType::Stormy) ? MiiExpression::Surprise : MiiExpression::OpenMouth;
        }
        switch (weather) {
            case WeatherType::Sunny:        return MiiExpression::Smile;
            case WeatherType::PartlyCloudy: return MiiExpression::Neutral;
            case WeatherType::Rainy:        return MiiExpression::Sorrow;
            case WeatherType::Stormy:       return MiiExpression::Surprise;
            case WeatherType::Snowy:        return MiiExpression::Blink;
            default:                        return MiiExpression::Neutral;
        }
    }

    void Update(float dt) {
        time += dt;
        if (popTimer < 1.0f) {
            popTimer = std::min(1.0f, popTimer + dt * 2.4f);
        }

        float pop = EaseOutBack(popTimer);
        bool glancingAtPaper = (std::sin(time * 1.1f) > 0.35f) && !isTalking;

        float talkBounce = isTalking ? std::abs(std::sin(time * 14.0f)) * -10.0f : 0.0f;
        float idleFloat  = std::sin(time * 2.5f) * 3.0f;

        headOffsetY  = (glancingAtPaper ? 12.0f : 0.0f) + talkBounce + idleFloat - (1.0f - pop) * 30.0f;
        paperOffsetY = (glancingAtPaper ? -6.0f : 4.0f) + idleFloat * 0.6f + (1.0f - pop) * 45.0f;

        float moodTilt = 0.0f;
        if (weather == WeatherType::Sunny)  moodTilt = std::sin(time * 3.0f) * 4.5f;
        if (weather == WeatherType::Rainy)  moodTilt = -5.0f;
        if (weather == WeatherType::Stormy) moodTilt = std::sin(time * 8.0f) * 3.5f;
        headTiltDeg = moodTilt;
    }

    static void DrawFilledCircle(SDL_Renderer* renderer, int cx, int cy, int radius) {
        for (int dy = -radius; dy <= radius; dy++) {
            int dx = static_cast<int>(std::sqrt(radius * radius - dy * dy));
            SDL_RenderDrawLine(renderer, cx - dx, cy + dy, cx + dx, cy + dy);
        }
    }

    static void DrawFilledEllipse(SDL_Renderer* renderer, int cx, int cy, int rx, int ry) {
        for (int dy = -ry; dy <= ry; ++dy) {
            const float ratio = static_cast<float>(dy) / ry;
            const int dx = static_cast<int>(rx * std::sqrt(std::max(0.0f, 1.0f - ratio * ratio)));
            SDL_RenderDrawLine(renderer, cx - dx, cy + dy, cx + dx, cy + dy);
        }
    }

    void RenderScene(SDL_Renderer* renderer, int screenW, int screenH) {
        // 1. Forecast Channel Blue Horizon Gradient
        for (int y = 0; y < screenH; y += 4) {
            float ratio = static_cast<float>(y) / screenH;
            Uint8 r = static_cast<Uint8>(10 + ratio * 25);
            Uint8 g = static_cast<Uint8>(32 + ratio * 75);
            Uint8 b = static_cast<Uint8>(85 + ratio * 125);
            SDL_SetRenderDrawColor(renderer, r, g, b, 255);
            SDL_Rect band = { 0, y, screenW, 4 };
            SDL_RenderFillRect(renderer, &band);
        }

        int centerX = screenW / 2;
        int baseY   = static_cast<int>(screenH * 0.68f);

        // 2. Stylized Mii Torso
        SDL_SetRenderDrawColor(renderer, shirtColor.r, shirtColor.g, shirtColor.b, 255);
        SDL_Rect torso = { centerX - 75, baseY - 20 + static_cast<int>(headOffsetY * 0.4f), 150, 140 };
        SDL_RenderFillRect(renderer, &torso);

        // 3. Stylized Mii Head & Expressive Cartoon Face
        int headX = centerX;
        int headY = baseY - 82 + static_cast<int>(headOffsetY);
        const int faceWidth = 45 + faceStyle % 8;
        const int faceHeight = 49 + (faceStyle / 2) % 7;
        SDL_SetRenderDrawColor(renderer, skinColor.r, skinColor.g, skinColor.b, 255);
        DrawFilledEllipse(renderer, headX, headY, faceWidth, faceHeight);

        SDL_SetRenderDrawColor(renderer, hairColor.r, hairColor.g, hairColor.b, 255);
        DrawFilledEllipse(renderer, headX, headY - 42, 49, 17);
        for (int i = -2; i <= 2; ++i) {
            const int offset = i * 18;
            DrawFilledCircle(renderer, headX + offset, headY - 48 + (i % 2 == 0 ? -2 : 2), 13);
        }
        if (hairStyle % 4 == 0) {
            DrawFilledEllipse(renderer, headX - 43, headY - 1, 10, 30);
            DrawFilledEllipse(renderer, headX + 43, headY - 1, 10, 30);
        } else if (hairStyle % 4 == 1) {
            DrawFilledCircle(renderer, headX - 15, headY - 48, 16);
            DrawFilledCircle(renderer, headX + 11, headY - 51, 16);
        } else if (hairStyle % 4 == 2) {
            DrawFilledEllipse(renderer, headX, headY - 53, 43, 10);
        }

        SDL_SetRenderDrawColor(renderer, eyeColor.r, eyeColor.g, eyeColor.b, 255);
        MiiExpression expr = GetMiiExpression();
        const int eyeGap = 14 + eyeDistance;
        const int eyeY = headY - 24 + eyeHeight / 8;
        const int eyeRadius = 3 + eyeScale / 4;
        if (expr == MiiExpression::Blink) {
            SDL_Rect leftEye  = { headX - eyeGap - 8, eyeY, 16, 4 };
            SDL_Rect rightEye = { headX + eyeGap - 8, eyeY, 16, 4 };
            SDL_RenderFillRect(renderer, &leftEye);
            SDL_RenderFillRect(renderer, &rightEye);
        } else {
            const int eyeR = (expr == MiiExpression::Surprise) ? 7 : eyeRadius;
            DrawFilledEllipse(renderer, headX - eyeGap, eyeY, eyeR, eyeR + (eyeStyle % 3));
            DrawFilledEllipse(renderer, headX + eyeGap, eyeY, eyeR, eyeR + (eyeStyle % 3));
        }

        SDL_SetRenderDrawColor(renderer, hairColor.r, hairColor.g, hairColor.b, 255);
        const int browY = eyeY - 12;
        SDL_RenderDrawLine(renderer, headX - eyeGap - 8, browY,
                           headX - eyeGap + 8, browY - static_cast<int>(browStyle % 4));
        SDL_RenderDrawLine(renderer, headX + eyeGap - 8, browY - static_cast<int>(browStyle % 4),
                           headX + eyeGap + 8, browY);

        SDL_SetRenderDrawColor(renderer, 183, 128, 104, 255);
        const int noseY = headY + 2 + noseStyle % 9;
        SDL_RenderDrawLine(renderer, headX, noseY, headX - 2, noseY + 8 + noseScale);

        if (expr == MiiExpression::OpenMouth || expr == MiiExpression::Surprise) {
            SDL_SetRenderDrawColor(renderer, 185, 55, 65, 255);
            DrawFilledEllipse(renderer, headX, headY + 22, 5 + mouthScale, 7 + mouthScale);
        } else if (expr == MiiExpression::Smile) {
            SDL_SetRenderDrawColor(renderer, 45, 35, 35, 255);
            SDL_RenderDrawLine(renderer, headX - 12, headY + 22, headX, headY + 27);
            SDL_RenderDrawLine(renderer, headX, headY + 27, headX + 12, headY + 22);
        } else if (expr == MiiExpression::Sorrow) {
            SDL_SetRenderDrawColor(renderer, 45, 35, 35, 255);
            SDL_RenderDrawLine(renderer, headX - 12, headY + 27, headX, headY + 22);
            SDL_RenderDrawLine(renderer, headX, headY + 22, headX + 12, headY + 27);
        } else {
            SDL_SetRenderDrawColor(renderer, 45, 35, 35, 255);
            SDL_Rect neutral = { headX - 8 - mouthScale / 2, headY + 23,
                                 16 + mouthScale, 3 };
            SDL_RenderFillRect(renderer, &neutral);
        }

        if (beardStyle != 0) {
            SDL_SetRenderDrawColor(renderer, facialHairColor.r, facialHairColor.g,
                                   facialHairColor.b, 255);
            DrawFilledEllipse(renderer, headX, headY + 34 + beardStyle,
                              17 + beardStyle, 7 + beardStyle / 2);
        }
        if (mustacheStyle != 0) {
            SDL_SetRenderDrawColor(renderer, facialHairColor.r, facialHairColor.g,
                                   facialHairColor.b, 255);
            DrawFilledEllipse(renderer, headX, headY + 19 + mustacheHeight / 6,
                              10 + mustacheScale, 3 + mustacheScale / 3);
        }
        if (glassesStyle != 0) {
            SDL_SetRenderDrawColor(renderer, glassesColor.r, glassesColor.g, glassesColor.b, 255);
            SDL_Rect leftLens = { headX - eyeGap - 11, eyeY - 8, 22, 17 };
            SDL_Rect rightLens = { headX + eyeGap - 11, eyeY - 8, 22, 17 };
            SDL_RenderDrawRect(renderer, &leftLens);
            SDL_RenderDrawRect(renderer, &rightLens);
            SDL_RenderDrawLine(renderer, headX - 2, eyeY, headX + 2, eyeY);
        }
        if (moleEnabled) {
            SDL_SetRenderDrawColor(renderer, 80, 55, 45, 255);
            const int molePosX = headX - faceWidth + (moleX * faceWidth * 2) / 31;
            const int molePosY = headY - faceHeight + (moleY * faceHeight * 2) / 31;
            DrawFilledCircle(renderer, molePosX, molePosY, 1 + moleScale / 5);
        }

        // 4. Folded Nintendo-Style Weather Newspaper Prop
        int paperW = 340;
        int paperH = 210;
        int paperX = centerX - (paperW / 2);
        int paperY = baseY + 10 + static_cast<int>(paperOffsetY);

        SDL_SetRenderDrawColor(renderer, 12, 24, 54, 110);
        SDL_Rect shadowRect = { paperX + 8, paperY + 10, paperW, paperH };
        SDL_RenderFillRect(renderer, &shadowRect);

        SDL_SetRenderDrawColor(renderer, 246, 244, 236, 255);
        SDL_Rect paperRect = { paperX, paperY, paperW, paperH };
        SDL_RenderFillRect(renderer, &paperRect);

        SDL_SetRenderDrawColor(renderer, 42, 130, 218, 255);
        SDL_Rect headerBar = { paperX + 16, paperY + 16, paperW - 32, 26 };
        SDL_RenderFillRect(renderer, &headerBar);

        SDL_SetRenderDrawColor(renderer, 185, 192, 204, 255);
        for (int row = 0; row < 5; row++) {
            int lineW = (row == 4) ? 105 : 150;
            SDL_Rect textLine = { paperX + 18, paperY + 58 + row * 22, lineW, 10 };
            SDL_RenderFillRect(renderer, &textLine);
        }

        // Bold Weather Emblem on Newspaper Front Page
        int iconX = paperX + paperW - 78;
        int iconY = paperY + 108;
        if (weather == WeatherType::Sunny) {
            SDL_SetRenderDrawColor(renderer, 255, 196, 36, 255);
            DrawFilledCircle(renderer, iconX, iconY, 34);
        } else if (weather == WeatherType::Rainy || weather == WeatherType::Stormy) {
            SDL_SetRenderDrawColor(renderer, 74, 158, 255, 255);
            DrawFilledCircle(renderer, iconX - 14, iconY, 22);
            DrawFilledCircle(renderer, iconX + 14, iconY, 22);
            DrawFilledCircle(renderer, iconX, iconY - 12, 24);
        } else {
            SDL_SetRenderDrawColor(renderer, 210, 222, 238, 255);
            DrawFilledCircle(renderer, iconX - 14, iconY, 22);
            DrawFilledCircle(renderer, iconX + 14, iconY, 22);
            DrawFilledCircle(renderer, iconX, iconY - 12, 24);
        }

        // 5. Mii Sphere Hands Holding the Newspaper Edges
        SDL_SetRenderDrawColor(renderer, skinColor.r, skinColor.g, skinColor.b, 255);
        DrawFilledCircle(renderer, paperX - 6,          paperY + 95, 24);
        DrawFilledCircle(renderer, paperX + paperW + 6, paperY + 95, 24);
    }
};
