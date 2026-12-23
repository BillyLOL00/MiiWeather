#pragma once
#include <SDL2/SDL.h>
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

    void RenderScene(SDL_Renderer* renderer, int screenW, int screenH, SDL_Color skinColor, SDL_Color shirtColor) {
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
        SDL_SetRenderDrawColor(renderer, skinColor.r, skinColor.g, skinColor.b, 255);
        DrawFilledCircle(renderer, headX, headY, 54);

        SDL_SetRenderDrawColor(renderer, 30, 30, 35, 255);
        MiiExpression expr = GetMiiExpression();
        if (expr == MiiExpression::Blink) {
            SDL_Rect leftEye  = { headX - 28, headY - 6, 16, 4 };
            SDL_Rect rightEye = { headX + 12, headY - 6, 16, 4 };
            SDL_RenderFillRect(renderer, &leftEye);
            SDL_RenderFillRect(renderer, &rightEye);
        } else {
            int eyeR = (expr == MiiExpression::Surprise) ? 7 : 5;
            DrawFilledCircle(renderer, headX - 20, headY - 6, eyeR);
            DrawFilledCircle(renderer, headX + 20, headY - 6, eyeR);
        }

        if (expr == MiiExpression::OpenMouth || expr == MiiExpression::Surprise) {
            SDL_SetRenderDrawColor(renderer, 185, 55, 65, 255);
            DrawFilledCircle(renderer, headX, headY + 20, 11);
        } else if (expr == MiiExpression::Smile) {
            SDL_SetRenderDrawColor(renderer, 45, 35, 35, 255);
            SDL_Rect smile = { headX - 16, headY + 18, 32, 6 };
            SDL_RenderFillRect(renderer, &smile);
        } else if (expr == MiiExpression::Sorrow) {
            SDL_SetRenderDrawColor(renderer, 45, 35, 35, 255);
            SDL_Rect frown = { headX - 14, headY + 22, 28, 5 };
            SDL_RenderFillRect(renderer, &frown);
        } else {
            SDL_SetRenderDrawColor(renderer, 45, 35, 35, 255);
            SDL_Rect neutral = { headX - 12, headY + 20, 24, 4 };
            SDL_RenderFillRect(renderer, &neutral);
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
