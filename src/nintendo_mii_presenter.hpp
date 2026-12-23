#pragma once
#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_ttf.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

enum class WeatherType {
    Sunny,
    PartlyCloudy,
    Rainy,
    Stormy,
    Snowy
};

enum class MiiExpr {
    Normal,
    Smile,
    TalkHappy,
    Surprise,
    Sorrow,
    Blink
};

struct DailyForecast {
    std::string dayName;
    int wmoCode = 0;
    int highF = 70;
    int lowF = 50;
};

struct MiiAnchorProfile {
    std::string name;
    std::string folderName;
    uint8_t height;
    uint8_t build;
};

inline WeatherType WeatherTypeFromWMO(int wmoCode) {
    if (wmoCode == 0 || wmoCode == 1) return WeatherType::Sunny;
    if (wmoCode == 2 || wmoCode == 3 || wmoCode == 45 || wmoCode == 48) return WeatherType::PartlyCloudy;
    if ((wmoCode >= 51 && wmoCode <= 67) || (wmoCode >= 80 && wmoCode <= 82)) return WeatherType::Rainy;
    if ((wmoCode >= 71 && wmoCode <= 77) || wmoCode == 85 || wmoCode == 86) return WeatherType::Snowy;
    if (wmoCode >= 95) return WeatherType::Stormy;
    return WeatherType::PartlyCloudy;
}

inline const char* ShortWMOLabel(int code, bool isDay = true) {
    if (code == 0) return isDay ? "SUNNY" : "CLEAR";
    if (code == 1 || code == 2) return "PARTLY";
    if (code == 3) return "CLOUDY";
    if (code == 45 || code == 48) return "FOG";
    if (code >= 51 && code <= 67) return "RAIN";
    if (code >= 71 && code <= 77) return "SNOW";
    if (code >= 80 && code <= 82) return "SHOWERS";
    if (code >= 95) return "STORM";
    return "MILD";
}

struct NintendoMiiPresenter {
    float time = 0.0f;
    float popTimer = 0.0f;
    float blinkTimer = 0.0f;
    bool isBlinking = false;
    bool isTalking = false;
    bool mouthOpen = false;
    bool isDay = true;
    WeatherType weather = WeatherType::Sunny;

    float headOffsetY = 0.0f;
    float paperOffsetY = 0.0f;

    std::string loadedMiiFolder;
    SDL_Texture* texNeutral = nullptr;
    SDL_Texture* texTalk = nullptr;
    SDL_Texture* texHappy = nullptr;
    SDL_Texture* texSurprised = nullptr;
    SDL_Texture* texWorried = nullptr;
    SDL_Texture* texBlink = nullptr;

    void FreeSprites() {
        SDL_Texture** list[] = { &texNeutral, &texTalk, &texHappy, &texSurprised, &texWorried, &texBlink };
        for (auto* t : list) {
            if (*t) {
                SDL_DestroyTexture(*t);
                *t = nullptr;
            }
        }
        loadedMiiFolder.clear();
    }

    void EnsureMiiSpritesLoaded(SDL_Renderer* renderer, const std::string& folderName) {
        if (loadedMiiFolder == folderName) return;
        FreeSprites();
        loadedMiiFolder = folderName;
        if (folderName.empty()) return;

        auto tryLoad = [&](const char* file) -> SDL_Texture* {
            char path[256];
            std::snprintf(path, sizeof(path), "sd:/wiiu/apps/MiiWeather/miis/%s/%s", folderName.c_str(), file);
            SDL_Texture* t = IMG_LoadTexture(renderer, path);
            if (!t) {
                std::snprintf(path, sizeof(path), "fs:/vol/content/miis/%s/%s", folderName.c_str(), file);
                t = IMG_LoadTexture(renderer, path);
            }
            if (!t) {
                std::snprintf(path, sizeof(path), "assets/miis/%s/%s", folderName.c_str(), file);
                t = IMG_LoadTexture(renderer, path);
            }
            return t;
        };

        texNeutral   = tryLoad("neutral.png");
        texTalk      = tryLoad("talk.png");
        texHappy     = tryLoad("happy.png");
        texSurprised = tryLoad("surprised.png");
        texWorried   = tryLoad("worried.png");
        texBlink     = tryLoad("blink.png");
    }

    static float EaseOutBack(float t) {
        if (t >= 1.0f) return 1.0f;
        const float c1 = 1.70158f;
        const float c3 = c1 + 1.0f;
        return 1.0f + c3 * std::pow(t - 1.0f, 3.0f) + c1 * std::pow(t - 1.0f, 2.0f);
    }

    void OnWeatherChanged(WeatherType newWeather, bool dayFlag) {
        weather = newWeather;
        isDay = dayFlag;
        popTimer = 0.0f;
    }

    MiiExpr GetMiiExpression() const {
        if (isTalking) return MiiExpr::TalkHappy;
        if (isBlinking) return MiiExpr::Blink;
        switch (weather) {
            case WeatherType::Sunny:        return MiiExpr::Smile;
            case WeatherType::PartlyCloudy: return MiiExpr::Normal;
            case WeatherType::Rainy:        return MiiExpr::Sorrow;
            case WeatherType::Stormy:       return MiiExpr::Surprise;
            case WeatherType::Snowy:        return MiiExpr::Sorrow;
            default:                        return MiiExpr::Normal;
        }
    }

    void Update(float dt) {
        time += dt;
        if (popTimer < 1.0f) popTimer = std::min(1.0f, popTimer + dt * 2.4f);

        blinkTimer += dt;
        if (!isBlinking && blinkTimer >= 3.4f) {
            isBlinking = true;
            blinkTimer = 0.0f;
        } else if (isBlinking && blinkTimer >= 0.14f) {
            isBlinking = false;
            blinkTimer = 0.0f;
        }

        float pop = EaseOutBack(popTimer);
        bool glancingAtPaper = (std::sin(time * 1.15f) > 0.42f) && !isTalking;
        float talkBounce = isTalking ? std::abs(std::sin(time * 15.0f)) * -5.0f : 0.0f;
        float idleFloat  = std::sin(time * 2.4f) * 2.5f;

        headOffsetY  = (glancingAtPaper ? 6.0f : 0.0f) + talkBounce + idleFloat - (1.0f - pop) * 18.0f;
        paperOffsetY = (glancingAtPaper ? -3.0f : 2.0f) + idleFloat * 0.5f + (1.0f - pop) * 20.0f;
    }

    static void DrawFilledCircle(SDL_Renderer* renderer, int cx, int cy, int radius) {
        for (int dy = -radius; dy <= radius; dy++) {
            int dx = static_cast<int>(std::sqrt(radius * radius - dy * dy));
            SDL_RenderDrawLine(renderer, cx - dx, cy + dy, cx + dx, cy + dy);
        }
    }

    static void DrawFilledEllipse(SDL_Renderer* renderer, int cx, int cy, int rx, int ry) {
        if (rx <= 0 || ry <= 0) return;
        for (int dy = -ry; dy <= ry; dy++) {
            float norm = static_cast<float>(dy) / static_cast<float>(ry);
            int dx = static_cast<int>(rx * std::sqrt(std::max(0.0f, 1.0f - norm * norm)));
            SDL_RenderDrawLine(renderer, cx - dx, cy + dy, cx + dx, cy + dy);
        }
    }

    static void DrawTextSimple(SDL_Renderer* renderer, TTF_Font* font, const std::string& text,
                               int x, int y, SDL_Color color, bool center = false) {
        if (!font || text.empty()) return;
        struct CachedGlyph { SDL_Texture* tex = nullptr; int w = 0; int h = 0; uint32_t lastUsed = 0; };
        static std::vector<std::pair<std::string, CachedGlyph>> cache;
        static uint32_t frameTick = 0;
        frameTick++;

        char keyBuf[64];
        std::snprintf(keyBuf, sizeof(keyBuf), "%p_%02x%02x%02x_", (void*)font, color.r, color.g, color.b);
        std::string key = std::string(keyBuf) + text;

        for (auto& entry : cache) {
            if (entry.first == key) {
                entry.second.lastUsed = frameTick;
                SDL_Rect dst = { center ? (x - entry.second.w / 2) : x, y, entry.second.w, entry.second.h };
                SDL_RenderCopy(renderer, entry.second.tex, nullptr, &dst);
                return;
            }
        }

        SDL_Surface* surf = TTF_RenderUTF8_Blended(font, text.c_str(), color);
        if (!surf) return;
        SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer, surf);
        int w = surf->w, h = surf->h;
        SDL_FreeSurface(surf);
        if (!tex) return;

        if (cache.size() >= 96) {
            auto oldest = std::min_element(cache.begin(), cache.end(),
                [](const auto& a, const auto& b) { return a.second.lastUsed < b.second.lastUsed; });
            if (oldest->second.tex) SDL_DestroyTexture(oldest->second.tex);
            cache.erase(oldest);
        }
        cache.push_back({ key, { tex, w, h, frameTick } });

        SDL_Rect dst = { center ? (x - w / 2) : x, y, w, h };
        SDL_RenderCopy(renderer, tex, nullptr, &dst);
    }

    static void DrawFrostedGlassCard(SDL_Renderer* renderer, SDL_Rect r, SDL_Color tint, bool elevated = true) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        if (elevated) {
            SDL_SetRenderDrawColor(renderer, 6, 14, 34, 95);
            SDL_Rect shadow = { r.x + 5, r.y + 7, r.w, r.h };
            SDL_RenderFillRect(renderer, &shadow);
        }
        SDL_SetRenderDrawColor(renderer, tint.r, tint.g, tint.b, tint.a);
        SDL_RenderFillRect(renderer, &r);

        int sheenH = std::min(28, r.h / 3);
        for (int i = 0; i < sheenH; i++) {
            Uint8 alpha = static_cast<Uint8>(38 * (1.0f - static_cast<float>(i) / sheenH));
            SDL_SetRenderDrawColor(renderer, 255, 255, 255, alpha);
            SDL_RenderDrawLine(renderer, r.x + 1, r.y + 1 + i, r.x + r.w - 2, r.y + 1 + i);
        }

        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 145);
        SDL_RenderDrawLine(renderer, r.x, r.y, r.x + r.w - 1, r.y);
        SDL_RenderDrawLine(renderer, r.x, r.y, r.x, r.y + r.h - 1);

        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 55);
        SDL_RenderDrawLine(renderer, r.x, r.y + r.h - 1, r.x + r.w - 1, r.y + r.h - 1);
        SDL_RenderDrawLine(renderer, r.x + r.w - 1, r.y, r.x + r.w - 1, r.y + r.h - 1);
    }
    void RenderLoadingScreen(SDL_Renderer* renderer, TTF_Font* fontMed, TTF_Font* fontSmall,
                             int screenW, int screenH, float animTime, const std::string& statusText) {
        for (int y = 0; y < screenH; y += 4) {
            float ratio = static_cast<float>(y) / screenH;
            Uint8 r = static_cast<Uint8>(248 - ratio * 42);
            Uint8 g = static_cast<Uint8>(252 - ratio * 22);
            Uint8 b = static_cast<Uint8>(255);
            SDL_SetRenderDrawColor(renderer, r, g, b, 255);
            SDL_Rect band = { 0, y, screenW, 4 };
            SDL_RenderFillRect(renderer, &band);
        }

        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        for (int i = 0; i < 9; i++) {
            int bx = ((i * 173 + static_cast<int>(animTime * (18 + i * 3))) % (screenW + 120)) - 60;
            int by = screenH - ((i * 97 + static_cast<int>(animTime * (26 + i * 4))) % (screenH + 120)) + 60;
            int br = 24 + (i % 4) * 14;
            SDL_SetRenderDrawColor(renderer, 120, 200, 255, 38);
            DrawFilledCircle(renderer, bx, by, br);
        }

        SDL_Rect card = { screenW / 2 - 250, screenH / 2 - 115, 500, 230 };
        DrawFrostedGlassCard(renderer, card, { 255, 255, 255, 210 }, true);

        int cx = screenW / 2;
        int cy = screenH / 2 - 28;
        const int numDots = 10;
        for (int i = 0; i < numDots; i++) {
            float angle = (static_cast<float>(i) / numDots) * 6.28318f;
            float phase = std::fmod(animTime * 2.2f - static_cast<float>(i) / numDots + 10.0f, 1.0f);
            float pulse = std::max(0.25f, 1.0f - phase);
            int dotR = static_cast<int>(5 + pulse * 6);
            int dx = cx + static_cast<int>(std::cos(angle) * 42.0f);
            int dy = cy + static_cast<int>(std::sin(angle) * 42.0f);

            SDL_SetRenderDrawColor(renderer, 25, 155, 235, static_cast<Uint8>(75 + pulse * 180));
            DrawFilledCircle(renderer, dx, dy, dotR);
        }

        DrawTextSimple(renderer, fontMed, statusText, cx, cy + 68, { 35, 65, 110, 255 }, true);
        DrawTextSimple(renderer, fontSmall, "MiiWeather Channel", cx, cy + 104, { 95, 135, 180, 255 }, true);
    }

    static void DrawWeatherIcon(SDL_Renderer* renderer, int wmoCode, bool dayTime, int cx, int cy, int scale) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        if (wmoCode == 0) {
            if (dayTime) {
                SDL_SetRenderDrawColor(renderer, 255, 215, 60, 75);
                DrawFilledCircle(renderer, cx, cy, scale + 6);
                SDL_SetRenderDrawColor(renderer, 255, 200, 35, 255);
                DrawFilledCircle(renderer, cx, cy, scale);
            } else {
                SDL_SetRenderDrawColor(renderer, 250, 238, 165, 255);
                DrawFilledCircle(renderer, cx, cy, scale);
                SDL_SetRenderDrawColor(renderer, 22, 46, 98, 255);
                DrawFilledCircle(renderer, cx + scale / 2, cy - scale / 4, scale - 2);
                SDL_SetRenderDrawColor(renderer, 255, 255, 220, 255);
                DrawFilledCircle(renderer, cx + scale - 2, cy - scale + 2, 2);
                DrawFilledCircle(renderer, cx - scale + 2, cy + scale - 4, 2);
            }
            return;
        }

        if (wmoCode == 1 || wmoCode == 2) {
            SDL_SetRenderDrawColor(renderer, dayTime ? 255 : 245, dayTime ? 200 : 235, dayTime ? 35 : 170, 255);
            DrawFilledCircle(renderer, cx - scale / 2, cy - scale / 3, scale * 2 / 3);
        }

        SDL_SetRenderDrawColor(renderer, 185, 205, 230, 140);
        DrawFilledCircle(renderer, cx - scale / 2, cy + 4, scale * 2 / 3);
        DrawFilledCircle(renderer, cx + scale / 2, cy + 4, scale * 2 / 3);

        SDL_SetRenderDrawColor(renderer, 242, 248, 255, 255);
        DrawFilledCircle(renderer, cx - scale / 2, cy + 2, scale * 2 / 3);
        DrawFilledCircle(renderer, cx + scale / 2, cy + 2, scale * 2 / 3);
        DrawFilledCircle(renderer, cx, cy - scale / 3 + 2, scale * 3 / 4);

        if ((wmoCode >= 51 && wmoCode <= 67) || (wmoCode >= 80 && wmoCode <= 82) || wmoCode >= 95) {
            SDL_SetRenderDrawColor(renderer, 95, 185, 255, 255);
            for (int r = -1; r <= 1; r++) {
                SDL_RenderDrawLine(renderer, cx + r * 8, cy + scale - 2, cx + r * 8 - 3, cy + scale + 7);
            }
        } else if ((wmoCode >= 71 && wmoCode <= 77) || wmoCode == 85 || wmoCode == 86) {
            SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
            for (int r = -1; r <= 1; r++) {
                DrawFilledCircle(renderer, cx + r * 8, cy + scale + 3, 2);
            }
        }
    }

    void RenderBackdrop(SDL_Renderer* renderer, int screenW, int screenH) {
        static SDL_Texture* skyTex = nullptr;
        static int cachedKey = -1;
        int currentKey = (static_cast<int>(weather) * 2) + (isDay ? 1 : 0);

        if (!skyTex || cachedKey != currentKey) {
            if (skyTex) SDL_DestroyTexture(skyTex);
            skyTex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, screenW, screenH);
            cachedKey = currentKey;
            if (skyTex) {
                SDL_SetRenderTarget(renderer, skyTex);
                for (int y = 0; y < screenH; y += 4) {
                    float ratio = static_cast<float>(y) / screenH;
                    Uint8 r, g, b;
                    if (!isDay) {
                        r = static_cast<Uint8>(8 + ratio * 16);
                        g = static_cast<Uint8>(16 + ratio * 34);
                        b = static_cast<Uint8>(48 + ratio * 65);
                    } else if (weather == WeatherType::Sunny) {
                        r = static_cast<Uint8>(24 + ratio * 55);
                        g = static_cast<Uint8>(115 + ratio * 75);
                        b = static_cast<Uint8>(215 + ratio * 35);
                    } else if (weather == WeatherType::Rainy || weather == WeatherType::Stormy) {
                        r = static_cast<Uint8>(26 + ratio * 28);
                        g = static_cast<Uint8>(45 + ratio * 42);
                        b = static_cast<Uint8>(82 + ratio * 55);
                    } else {
                        r = static_cast<Uint8>(40 + ratio * 50);
                        g = static_cast<Uint8>(95 + ratio * 65);
                        b = static_cast<Uint8>(168 + ratio * 55);
                    }
                    SDL_SetRenderDrawColor(renderer, r, g, b, 255);
                    SDL_Rect band = { 0, y, screenW, 4 };
                    SDL_RenderFillRect(renderer, &band);
                }
                if (!isDay) {
                    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                    for (int i = 0; i < 36; i++) {
                        int sx = (i * 197 + 43) % screenW;
                        int sy = (i * 89 + 19) % (screenH - 120);
                        SDL_SetRenderDrawColor(renderer, 255, 255, 235, 190);
                        DrawFilledCircle(renderer, sx, sy, (i % 4 == 0) ? 2 : 1);
                    }
                }
                SDL_SetRenderTarget(renderer, nullptr);
            }
        }

        if (skyTex) {
            SDL_RenderCopy(renderer, skyTex, nullptr, nullptr);
        }
    }
    void RenderReporterBox(SDL_Renderer* renderer, TTF_Font* fontSmall, const SDL_Rect& box,
                           const MiiAnchorProfile& mii) {
        DrawFrostedGlassCard(renderer, box, { 16, 38, 84, 155 }, true);
        SDL_RenderSetClipRect(renderer, &box);

        int cx = box.x + box.w / 2;
        int baseY = box.y + box.h - 24;
        int headOffY = static_cast<int>(headOffsetY);
        int paperOffY = static_cast<int>(paperOffsetY);

        EnsureMiiSpritesLoaded(renderer, mii.folderName);
        MiiExpr expr = GetMiiExpression();
        SDL_Texture* activeSprite = texNeutral;
        if (expr == MiiExpr::TalkHappy && texTalk) activeSprite = texTalk;
        else if (expr == MiiExpr::Smile && texHappy) activeSprite = texHappy;
        else if (expr == MiiExpr::Surprise && texSurprised) activeSprite = texSurprised;
        else if (expr == MiiExpr::Sorrow && texWorried) activeSprite = texWorried;
        else if (expr == MiiExpr::Blink && texBlink) activeSprite = texBlink;

        if (activeSprite) {
            SDL_Rect sprDst = { box.x + 14, box.y + 24 + headOffY / 2, box.w - 28, box.h - 46 };
            SDL_RenderCopy(renderer, activeSprite, nullptr, &sprDst);
        } else {
            int torsoY = baseY - 62 + headOffY / 3;
            SDL_SetRenderDrawColor(renderer, 18, 26, 48, 255);
            DrawFilledEllipse(renderer, cx, torsoY + 24, 58, 44);
            SDL_SetRenderDrawColor(renderer, 28, 42, 74, 255);
            DrawFilledEllipse(renderer, cx - 2, torsoY + 21, 55, 42);

            SDL_SetRenderDrawColor(renderer, 246, 249, 255, 255);
            for (int row = 0; row < 26; row++) {
                int halfW = 16 - row / 2;
                SDL_RenderDrawLine(renderer, cx - halfW, torsoY - 6 + row, cx + halfW, torsoY - 6 + row);
            }
            SDL_SetRenderDrawColor(renderer, 34, 98, 218, 255);
            SDL_Rect tieKnot = { cx - 4, torsoY - 2, 8, 7 };
            SDL_Rect tieBody = { cx - 3, torsoY + 5, 6, 18 };
            SDL_RenderFillRect(renderer, &tieKnot);
            SDL_RenderFillRect(renderer, &tieBody);

            int headX = cx;
            int headY = torsoY - 45 + headOffY;
            int headR = 39;

            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer, 12, 18, 38, 95);
            DrawFilledEllipse(renderer, headX, headY + headR - 1, 24, 9);

            SDL_SetRenderDrawColor(renderer, 224, 184, 152, 255);
            DrawFilledEllipse(renderer, headX - headR + 1, headY + 4, 6, 10);
            DrawFilledEllipse(renderer, headX + headR - 1, headY + 4, 6, 10);

            SDL_SetRenderDrawColor(renderer, 222, 182, 150, 255);
            DrawFilledEllipse(renderer, headX, headY + 2, headR - 1, headR + 2);
            SDL_SetRenderDrawColor(renderer, 252, 222, 196, 255);
            DrawFilledEllipse(renderer, headX - 2, headY, headR - 3, headR);

            SDL_SetRenderDrawColor(renderer, 74, 52, 34, 255);
            SDL_Rect hairBase = { headX - headR + 2, headY - 34, (headR - 2) * 2, 16 };
            SDL_RenderFillRect(renderer, &hairBase);

            SDL_Rect sideL = { headX - headR + 1, headY - 22, 6, 22 };
            SDL_Rect sideR = { headX + headR - 7, headY - 22, 6, 22 };
            SDL_RenderFillRect(renderer, &sideL);
            SDL_RenderFillRect(renderer, &sideR);

            const int spikeOffsets[6] = { -30, -18, -6, 6, 18, 30 };
            for (int s = 0; s < 6; s++) {
                int sx = headX + spikeOffsets[s];
                int syTop = headY - 44 - (s % 2) * 3;
                for (int h = 0; h < 13; h++) {
                    int w = (h * 7) / 13;
                    SDL_RenderDrawLine(renderer, sx - w, syTop + h, sx + w, syTop + h);
                }
            }
            SDL_SetRenderDrawColor(renderer, 118, 86, 58, 180);
            SDL_Rect hairSheen = { headX - 24, headY - 29, 48, 4 };
            SDL_RenderFillRect(renderer, &hairSheen);

            int eyeY = headY - 1;
            int browY = eyeY - 12;
            SDL_SetRenderDrawColor(renderer, 34, 22, 14, 255);
            for (int t = 0; t < 4; t++) {
                if (expr == MiiExpr::Surprise) {
                    SDL_RenderDrawLine(renderer, headX - 25, browY - 1 + t, headX - 10, browY - 3 + t);
                    SDL_RenderDrawLine(renderer, headX + 10, browY - 3 + t, headX + 25, browY - 1 + t);
                } else {
                    SDL_RenderDrawLine(renderer, headX - 25, browY - 2 + t, headX - 10, browY + 3 + t);
                    SDL_RenderDrawLine(renderer, headX + 10, browY + 3 + t, headX + 25, browY - 2 + t);
                }
            }
            if (expr == MiiExpr::Blink || expr == MiiExpr::TalkHappy) {
                SDL_SetRenderDrawColor(renderer, 30, 24, 24, 255);
                SDL_Rect closedL = { headX - 22, eyeY, 12, 3 };
                SDL_Rect closedR = { headX + 10, eyeY, 12, 3 };
                SDL_RenderFillRect(renderer, &closedL);
                SDL_RenderFillRect(renderer, &closedR);
            } else {
                int rx = (expr == MiiExpr::Surprise) ? 6 : 5;
                int ry = (expr == MiiExpr::Surprise) ? 7 : 6;
                SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
                DrawFilledEllipse(renderer, headX - 16, eyeY, rx, ry);
                DrawFilledEllipse(renderer, headX + 16, eyeY, rx, ry);

                SDL_SetRenderDrawColor(renderer, 26, 46, 82, 255);
                DrawFilledCircle(renderer, headX - 16, eyeY, rx - 1);
                DrawFilledCircle(renderer, headX + 16, eyeY, rx - 1);

                SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
                DrawFilledCircle(renderer, headX - 18, eyeY - 2, 2);
                DrawFilledCircle(renderer, headX + 14, eyeY - 2, 2);
            }

            SDL_Rect lensL = { headX - 28, eyeY - 8, 23, 15 };
            SDL_Rect lensR = { headX + 5,  eyeY - 8, 23, 15 };
            SDL_SetRenderDrawColor(renderer, 95, 165, 235, 82);
            SDL_RenderFillRect(renderer, &lensL);
            SDL_RenderFillRect(renderer, &lensR);

            SDL_SetRenderDrawColor(renderer, 255, 255, 255, 95);
            SDL_RenderDrawLine(renderer, lensL.x + 3, lensL.y + 11, lensL.x + 11, lensL.y + 3);
            SDL_RenderDrawLine(renderer, lensR.x + 3, lensR.y + 11, lensR.x + 11, lensR.y + 3);

            SDL_SetRenderDrawColor(renderer, 20, 22, 28, 255);
            SDL_RenderDrawRect(renderer, &lensL);
            SDL_RenderDrawRect(renderer, &lensR);
            SDL_Rect frameL2 = { lensL.x - 1, lensL.y - 1, lensL.w + 2, lensL.h + 2 };
            SDL_Rect frameR2 = { lensR.x - 1, lensR.y - 1, lensR.w + 2, lensR.h + 2 };
            SDL_RenderDrawRect(renderer, &frameL2);
            SDL_RenderDrawRect(renderer, &frameR2);

            SDL_Rect bridge = { headX - 5, eyeY - 3, 10, 3 };
            SDL_Rect armL   = { headX - headR + 1, eyeY - 3, 10, 3 };
            SDL_Rect armR   = { headX + headR - 11, eyeY - 3, 10, 3 };
            SDL_RenderFillRect(renderer, &bridge);
            SDL_RenderFillRect(renderer, &armL);
            SDL_RenderFillRect(renderer, &armR);

            SDL_SetRenderDrawColor(renderer, 45, 32, 26, 255);
            SDL_RenderDrawLine(renderer, headX - 1, headY + 7, headX - 3, headY + 13);
            SDL_RenderDrawLine(renderer, headX - 3, headY + 13, headX + 2, headY + 13);

            int mouthY = headY + 22;
            if ((expr == MiiExpr::TalkHappy && mouthOpen) || expr == MiiExpr::Surprise) {
                SDL_SetRenderDrawColor(renderer, 165, 48, 58, 255);
                DrawFilledEllipse(renderer, headX, mouthY, 8, 6);
                SDL_SetRenderDrawColor(renderer, 235, 115, 120, 255);
                DrawFilledEllipse(renderer, headX, mouthY + 2, 4, 2);
            } else if (expr == MiiExpr::TalkHappy || expr == MiiExpr::Smile) {
                SDL_SetRenderDrawColor(renderer, 180, 55, 65, 255);
                DrawFilledEllipse(renderer, headX, mouthY, 11, 5);
                SDL_SetRenderDrawColor(renderer, 252, 222, 196, 255);
                SDL_Rect cutTop = { headX - 12, mouthY - 6, 24, 6 };
                SDL_RenderFillRect(renderer, &cutTop);
            } else if (expr == MiiExpr::Sorrow) {
                SDL_SetRenderDrawColor(renderer, 45, 30, 30, 255);
                SDL_RenderDrawLine(renderer, headX - 9, mouthY + 2, headX - 3, mouthY - 1);
                SDL_RenderDrawLine(renderer, headX - 3, mouthY - 1, headX + 3, mouthY + 2);
                SDL_RenderDrawLine(renderer, headX + 3, mouthY + 2, headX + 9, mouthY - 1);
            } else {
                SDL_SetRenderDrawColor(renderer, 35, 24, 24, 255);
                for (int t = 0; t < 2; t++) {
                    SDL_RenderDrawLine(renderer, headX - 9, mouthY + t, headX + 4, mouthY + t);
                    SDL_RenderDrawLine(renderer, headX + 4, mouthY + t, headX + 11, mouthY - 4 + t);
                }
            }
        }

        int paperW = 136;
        int paperH = 66;
        int paperX = cx - paperW / 2;
        int paperY = baseY - 38 + paperOffY;

        SDL_SetRenderDrawColor(renderer, 8, 16, 36, 120);
        SDL_Rect pShadow = { paperX + 4, paperY + 5, paperW, paperH };
        SDL_RenderFillRect(renderer, &pShadow);

        SDL_Rect leftPage  = { paperX, paperY, paperW / 2, paperH };
        SDL_Rect rightPage = { paperX + paperW / 2, paperY + 1, paperW / 2, paperH - 1 };
        SDL_SetRenderDrawColor(renderer, 246, 243, 233, 255);
        SDL_RenderFillRect(renderer, &leftPage);
        SDL_SetRenderDrawColor(renderer, 232, 228, 216, 255);
        SDL_RenderFillRect(renderer, &rightPage);

        SDL_SetRenderDrawColor(renderer, 175, 172, 162, 255);
        SDL_RenderDrawLine(renderer, paperX + paperW / 2, paperY, paperX + paperW / 2, paperY + paperH);

        SDL_SetRenderDrawColor(renderer, 34, 122, 210, 255);
        SDL_Rect masthead = { paperX + 6, paperY + 5, paperW - 12, 9 };
        SDL_RenderFillRect(renderer, &masthead);

        SDL_SetRenderDrawColor(renderer, 165, 172, 184, 255);
        for (int r = 0; r < 4; r++) {
            SDL_Rect colL = { paperX + 7, paperY + 19 + r * 9, 52, 4 };
            SDL_RenderFillRect(renderer, &colL);
        }
        SDL_SetRenderDrawColor(renderer, 85, 165, 235, 255);
        SDL_Rect photoBox = { paperX + paperW / 2 + 8, paperY + 19, 50, 32 };
        SDL_RenderFillRect(renderer, &photoBox);
        DrawWeatherIcon(renderer, (weather == WeatherType::Sunny) ? 0 : 3, isDay,
                        photoBox.x + 25, photoBox.y + 16, 8);

        SDL_SetRenderDrawColor(renderer, 222, 182, 150, 255);
        DrawFilledCircle(renderer, paperX - 3, paperY + 28, 12);
        DrawFilledCircle(renderer, paperX + paperW + 3, paperY + 28, 12);

        SDL_SetRenderDrawColor(renderer, 252, 222, 196, 255);
        DrawFilledCircle(renderer, paperX - 4, paperY + 27, 10);
        DrawFilledCircle(renderer, paperX + paperW + 2, paperY + 27, 10);

        SDL_Rect desk = { box.x + 6, box.y + box.h - 16, box.w - 12, 14 };
        DrawFrostedGlassCard(renderer, desk, { 35, 115, 205, 210 }, false);

        SDL_Rect nameBadge = { box.x + 10, box.y + 8, box.w - 20, 24 };
        SDL_SetRenderDrawColor(renderer, 10, 24, 58, 190);
        SDL_RenderFillRect(renderer, &nameBadge);
        DrawTextSimple(renderer, fontSmall, mii.name, cx, box.y + 10, { 255, 255, 255, 255 }, true);

        SDL_RenderSetClipRect(renderer, nullptr);
    }
};
