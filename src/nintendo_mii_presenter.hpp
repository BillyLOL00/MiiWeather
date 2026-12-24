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
    int localHour = 12;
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

    void OnWeatherChanged(WeatherType newWeather, bool dayFlag, int hour24 = 12) {
        weather = newWeather;
        isDay = dayFlag;
        localHour = hour24;
        popTimer = 0.0f;
    }

    MiiExpr GetMiiExpression() const {
        if (isTalking) return MiiExpr::TalkHappy;
        if (isBlinking) return MiiExpr::Blink;
        switch (weather) {
            case WeatherType::PartlyCloudy: return MiiExpr::Normal;
            case WeatherType::Rainy:        return MiiExpr::Sorrow;
            case WeatherType::Stormy:       return MiiExpr::Surprise;
            case WeatherType::Snowy:        return MiiExpr::Sorrow;
            default:                        return MiiExpr::Normal;
        }
    }

    void Update(float dt) {
        time += dt;
        if (popTimer < 1.0f) popTimer = std::min(1.0f, popTimer + dt * 2.2f);

        blinkTimer += dt;
        if (!isBlinking && blinkTimer >= 3.4f) {
            isBlinking = true;
            blinkTimer = 0.0f;
        } else if (isBlinking && blinkTimer >= 0.14f) {
            isBlinking = false;
            blinkTimer = 0.0f;
        }

        float pop = EaseOutBack(popTimer);
        float breathe = std::sin(time * 2.1f);
        float talkBounce = isTalking ? (std::sin(time * 13.5f) * 0.5f + 0.5f) * -2.8f : 0.0f;

        headOffsetY  = breathe * 1.3f + talkBounce - (1.0f - pop) * 14.0f;
        paperOffsetY = -std::abs(breathe) * 1.8f + (1.0f - pop) * 12.0f;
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
    static void DrawRoundedFill(SDL_Renderer* renderer, SDL_Rect r, int radius, SDL_Color col) {
        if (r.w <= 0 || r.h <= 0) return;
        radius = std::min(radius, std::min(r.w / 2, r.h / 2));
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, col.r, col.g, col.b, col.a);

        SDL_Rect midV = { r.x + radius, r.y, r.w - radius * 2, r.h };
        SDL_Rect midL = { r.x, r.y + radius, radius, r.h - radius * 2 };
        SDL_Rect midR = { r.x + r.w - radius, r.y + radius, radius, r.h - radius * 2 };
        SDL_RenderFillRect(renderer, &midV);
        SDL_RenderFillRect(renderer, &midL);
        SDL_RenderFillRect(renderer, &midR);

        for (int dy = 0; dy < radius; dy++) {
            int offset = radius - static_cast<int>(std::sqrt(radius * radius - (radius - dy) * (radius - dy)));
            SDL_RenderDrawLine(renderer, r.x + offset, r.y + dy, r.x + r.w - 1 - offset, r.y + dy);
            SDL_RenderDrawLine(renderer, r.x + offset, r.y + r.h - 1 - dy, r.x + r.w - 1 - offset, r.y + r.h - 1 - dy);
        }
    }

    static void DrawRoundedOutline(SDL_Renderer* renderer, SDL_Rect r, int radius, SDL_Color col) {
        if (r.w <= 0 || r.h <= 0) return;
        radius = std::min(radius, std::min(r.w / 2, r.h / 2));
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, col.r, col.g, col.b, col.a);

        SDL_RenderDrawLine(renderer, r.x + radius, r.y, r.x + r.w - 1 - radius, r.y);
        SDL_RenderDrawLine(renderer, r.x + radius, r.y + r.h - 1, r.x + r.w - 1 - radius, r.y + r.h - 1);
        SDL_RenderDrawLine(renderer, r.x, r.y + radius, r.x, r.y + r.h - 1 - radius);
        SDL_RenderDrawLine(renderer, r.x + r.w - 1, r.y + radius, r.x + r.w - 1, r.y + r.h - 1 - radius);

        for (int dy = 0; dy < radius; dy++) {
            int offset = radius - static_cast<int>(std::sqrt(radius * radius - (radius - dy) * (radius - dy)));
            SDL_RenderDrawPoint(renderer, r.x + offset, r.y + dy);
            SDL_RenderDrawPoint(renderer, r.x + r.w - 1 - offset, r.y + dy);
            SDL_RenderDrawPoint(renderer, r.x + offset, r.y + r.h - 1 - dy);
            SDL_RenderDrawPoint(renderer, r.x + r.w - 1 - offset, r.y + r.h - 1 - dy);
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

    static void DrawFrostedGlassCard(SDL_Renderer* renderer, SDL_Rect r, SDL_Color tint, bool elevated = true, int radius = 20) {
        if (elevated) {
            SDL_Rect shadow = { r.x + 4, r.y + 6, r.w, r.h };
            DrawRoundedFill(renderer, shadow, radius, { 6, 16, 40, 62 });
        }
        DrawRoundedFill(renderer, r, radius, tint);

        SDL_Rect sheen = { r.x + 4, r.y + 2, r.w - 8, std::min(22, r.h / 3) };
        DrawRoundedFill(renderer, sheen, std::max(6, radius - 4), { 255, 255, 255, 28 });

        DrawRoundedOutline(renderer, r, radius, { 215, 242, 255, 135 });
    }

    void RenderLoadingScreen(SDL_Renderer* renderer, TTF_Font* fontMed, TTF_Font* fontSmall,
                             int screenW, int screenH, float animTime, const std::string& statusText) {
        // Official Wii U System Off-White / Cool-Gray Studio Canvas
        SDL_SetRenderDrawColor(renderer, 243, 246, 250, 255);
        SDL_RenderClear(renderer);

        // Subtle Wii U OS micro-dot grid texture
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, 198, 212, 228, 120);
        for (int gy = 16; gy < screenH; gy += 24) {
            for (int gx = 16; gx < screenW; gx += 24) {
                SDL_Rect dot = { gx, gy, 2, 2 };
                SDL_RenderFillRect(renderer, &dot);
            }
        }

        // Thin Wii U cyan accent bar along bottom edge
        SDL_SetRenderDrawColor(renderer, 0, 154, 199, 255);
        SDL_Rect bottomAccent = { 0, screenH - 6, screenW, 6 };
        SDL_RenderFillRect(renderer, &bottomAccent);

        int cx = screenW / 2;
        int cy = screenH / 2 - 38;

        // Clean Minimalist MiiWeather Channel Crest (Sun + Cloud Emblem)
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        DrawFilledCircle(renderer, cx, cy, 46);
        for (int a = 0; a < 360; a += 2) {
            float rad = a * 3.14159f / 180.0f;
            int rx = cx + static_cast<int>(std::cos(rad) * 46.0f);
            int ry = cy + static_cast<int>(std::sin(rad) * 46.0f);
            SDL_SetRenderDrawColor(renderer, 0, 154, 199, 180);
            SDL_RenderDrawPoint(renderer, rx, ry);
        }
        SDL_SetRenderDrawColor(renderer, 255, 196, 38, 255);
        DrawFilledCircle(renderer, cx - 10, cy - 8, 13);
        SDL_SetRenderDrawColor(renderer, 86, 174, 232, 255);
        DrawFilledCircle(renderer, cx + 6, cy + 5, 13);
        DrawFilledCircle(renderer, cx - 6, cy + 8, 10);
        DrawFilledCircle(renderer, cx + 16, cy + 8, 10);

        // Official Wii U Thin Rotating Crescent Spinner
        int spinY = cy + 74;
        const int segs = 16;
        for (int i = 0; i < segs; i++) {
            float angle = (static_cast<float>(i) / segs) * 6.28318f + animTime * 4.2f;
            float fade = static_cast<float>(i) / segs;
            int sx = cx + static_cast<int>(std::cos(angle) * 14.0f);
            int sy = spinY + static_cast<int>(std::sin(angle) * 14.0f);
            SDL_SetRenderDrawColor(renderer, 0, 154, 199, static_cast<Uint8>(fade * 245));
            DrawFilledCircle(renderer, sx, sy, 2);
        }

        // Clean Nintendo System Typography ("Welcome, [NNID NAME]" + "Please Wait!")
        DrawTextSimple(renderer, fontMed, statusText, cx, spinY + 28, { 44, 53, 64, 255 }, true);
        DrawTextSimple(renderer, fontSmall, "Please Wait!", cx, spinY + 62, { 110, 123, 139, 255 }, true);
    }

    static void DrawWeatherIcon(SDL_Renderer* renderer, int wmoCode, bool dayTime, int cx, int cy, int scale) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        if (wmoCode == 0) {
            if (dayTime) {
                SDL_SetRenderDrawColor(renderer, 255, 220, 75, 55);
                DrawFilledCircle(renderer, cx, cy, scale + 8);
                SDL_SetRenderDrawColor(renderer, 255, 205, 45, 225);
                DrawFilledCircle(renderer, cx, cy, scale);
            } else {
                SDL_SetRenderDrawColor(renderer, 250, 240, 175, 235);
                DrawFilledCircle(renderer, cx, cy, scale);
                SDL_SetRenderDrawColor(renderer, 28, 68, 138, 220);
                DrawFilledCircle(renderer, cx + scale / 2, cy - scale / 4, scale - 2);
                SDL_SetRenderDrawColor(renderer, 255, 255, 225, 240);
                DrawFilledCircle(renderer, cx + scale - 2, cy - scale + 2, 2);
            }
            return;
        }

        if (wmoCode == 1 || wmoCode == 2) {
            SDL_SetRenderDrawColor(renderer, dayTime ? 255 : 245, dayTime ? 205 : 235, dayTime ? 45 : 170, 225);
            DrawFilledCircle(renderer, cx - scale / 2, cy - scale / 3, scale * 2 / 3);
        }

        SDL_SetRenderDrawColor(renderer, 165, 210, 255, 95);
        DrawFilledCircle(renderer, cx - scale / 2, cy + 4, scale * 2 / 3);
        DrawFilledCircle(renderer, cx + scale / 2, cy + 4, scale * 2 / 3);

        SDL_SetRenderDrawColor(renderer, 230, 245, 255, 215);
        DrawFilledCircle(renderer, cx - scale / 2, cy + 2, scale * 2 / 3);
        DrawFilledCircle(renderer, cx + scale / 2, cy + 2, scale * 2 / 3);
        DrawFilledCircle(renderer, cx, cy - scale / 3 + 2, scale * 3 / 4);

        if ((wmoCode >= 51 && wmoCode <= 67) || (wmoCode >= 80 && wmoCode <= 82) || wmoCode >= 95) {
            SDL_SetRenderDrawColor(renderer, 110, 200, 255, 230);
            for (int r = -1; r <= 1; r++) {
                SDL_RenderDrawLine(renderer, cx + r * 8, cy + scale - 2, cx + r * 8 - 3, cy + scale + 7);
            }
        } else if ((wmoCode >= 71 && wmoCode <= 77) || wmoCode == 85 || wmoCode == 86) {
            SDL_SetRenderDrawColor(renderer, 255, 255, 255, 235);
            for (int r = -1; r <= 1; r++) {
                DrawFilledCircle(renderer, cx + r * 8, cy + scale + 3, 2);
            }
        }
    }

    static void DrawCoffeeMugWithRealSteam(SDL_Renderer* renderer, int deskX, int deskY, float animTime) {
        static SDL_Texture* mugTex = nullptr;
        static SDL_Texture* steamPuffTex = nullptr;

        if (!mugTex) {
            const int W = 44, H = 44;
            SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, W, H, 32, SDL_PIXELFORMAT_RGBA8888);
            if (s) {
                Uint32* px = static_cast<Uint32*>(s->pixels);
                float lx = -0.52f, ly = -0.48f, lz = 0.70f;
                for (int y = 0; y < H; y++) {
                    for (int x = 0; x < W; x++) {
                        Uint8 r = 0, g = 0, b = 0, a = 0;
                        float hx = (x - 31.0f) / 6.0f;
                        float hy = (y - 24.0f) / 8.0f;
                        float hDist = std::sqrt(hx * hx + hy * hy);
                        if (x >= 29 && hDist >= 0.50f && hDist <= 1.05f) {
                            float tube = 1.0f - std::abs(hDist - 0.77f) / 0.28f;
                            float shade = 0.55f + 0.45f * std::max(0.0f, tube);
                            r = static_cast<Uint8>(228 * shade);
                            g = static_cast<Uint8>(232 * shade);
                            b = static_cast<Uint8>(238 * shade);
                            a = static_cast<Uint8>(std::min(1.0f, tube * 3.0f) * 255);
                        }

                        float cx = 20.0f, halfW = 10.5f;
                        float dx = (x - cx) / halfW;
                        if (std::abs(dx) <= 1.0f && y >= 13 && y <= 38) {
                            float nz = std::sqrt(std::max(0.0f, 1.0f - dx * dx));
                            float diff = std::max(0.0f, dx * lx + nz * lz);
                            float halfVx = lx, halfVz = lz + 1.0f;
                            float hLen = std::sqrt(halfVx * halfVx + halfVz * halfVz);
                            float ndoth = std::max(0.0f, dx * (halfVx / hLen) + nz * (halfVz / hLen));
                            float spec = std::pow(ndoth, 28.0f) * 0.40f;
                            float rim  = std::pow(1.0f - nz, 3.0f) * 0.15f;
                            float lit = std::min(1.0f, 0.36f + diff * 0.54f + spec + rim);
                            float aa = std::min(1.0f, (1.0f - std::abs(dx)) * 10.5f);
                            r = static_cast<Uint8>(std::min(255.0f, 236.0f * lit + spec * 62.0f));
                            g = static_cast<Uint8>(std::min(255.0f, 240.0f * lit + spec * 65.0f));
                            b = static_cast<Uint8>(std::min(255.0f, 246.0f * lit + spec * 70.0f));
                            a = static_cast<Uint8>(aa * 255.0f);
                        }

                        float rx = (x - cx) / 10.5f;
                        float ry = (y - 13.0f) / 3.2f;
                        float rimDist = std::sqrt(rx * rx + ry * ry);
                        if (rimDist <= 1.02f) {
                            float aa = std::min(1.0f, (1.02f - rimDist) * 14.0f);
                            if (rimDist > 0.78f) {
                                r = 244; g = 246; b = 250;
                            } else {
                                float crema = std::max(0.0f, 1.0f - rimDist * 1.1f);
                                r = static_cast<Uint8>(46 + crema * 34);
                                g = static_cast<Uint8>(28 + crema * 20);
                                b = static_cast<Uint8>(18 + crema * 12);
                            }
                            a = static_cast<Uint8>(aa * 255.0f);
                        }
                        px[y * W + x] = SDL_MapRGBA(s->format, r, g, b, a);
                    }
                }
                mugTex = SDL_CreateTextureFromSurface(renderer, s);
                SDL_SetTextureBlendMode(mugTex, SDL_BLENDMODE_BLEND);
                SDL_FreeSurface(s);
            }
        }

        if (!steamPuffTex) {
            const int S = 32;
            SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, S, S, 32, SDL_PIXELFORMAT_RGBA8888);
            if (s) {
                Uint32* px = static_cast<Uint32*>(s->pixels);
                float mid = (S - 1) * 0.5f;
                for (int y = 0; y < S; y++) {
                    for (int x = 0; x < S; x++) {
                        float dx = (x - mid) / mid;
                        float dy = (y - mid) / mid;
                        float d2 = dx * dx + dy * dy;
                        float gauss = (d2 < 1.0f) ? std::exp(-d2 * 3.6f) * (1.0f - d2) : 0.0f;
                        px[y * S + x] = SDL_MapRGBA(s->format, 245, 250, 255, static_cast<Uint8>(gauss * 40.0f));
                    }
                }
                steamPuffTex = SDL_CreateTextureFromSurface(renderer, s);
                SDL_SetTextureBlendMode(steamPuffTex, SDL_BLENDMODE_BLEND);
                SDL_FreeSurface(s);
            }
        }

        SDL_SetRenderDrawColor(renderer, 10, 22, 48, 95);
        DrawFilledEllipse(renderer, deskX + 20, deskY + 1, 12, 3);
        if (mugTex) {
            SDL_Rect dst = { deskX, deskY - 35, 44, 44 };
            SDL_RenderCopy(renderer, mugTex, nullptr, &dst);
        }
        if (steamPuffTex) {
            for (int i = 0; i < 18; i++) {
                float life = std::fmod(animTime * 0.42f + static_cast<float>(i) / 18.0f, 1.0f);
                float riseY = (deskY - 24) - life * 38.0f;
                float curlX = (deskX + 20) + std::sin(life * 5.0f + i * 0.9f) * (2.0f + life * 5.5f);
                int size = static_cast<int>(10.0f + life * 18.0f);
                float fade = std::sin(life * 3.14159f);
                SDL_SetTextureAlphaMod(steamPuffTex, static_cast<Uint8>(fade * 190.0f));
                SDL_Rect pDst = { static_cast<int>(curlX) - size / 2, static_cast<int>(riseY) - size / 2, size, size };
                SDL_RenderCopy(renderer, steamPuffTex, nullptr, &pDst);
            }
        }
    }

    void RenderBackdrop(SDL_Renderer* renderer, int screenW, int screenH) {
        static SDL_Texture* skyTex = nullptr;
        static int cachedKey = -1;

        int todState = 2; // 0 = Night (8PM-4AM), 1 = Sunrise (5AM-7AM), 2 = Day (8AM-4PM), 3 = Sunset (5PM-7PM)
        if (localHour >= 20 || localHour < 5) todState = 0;
        else if (localHour >= 5 && localHour < 8) todState = 1;
        else if (localHour >= 17 && localHour < 20) todState = 3;

        int currentKey = (static_cast<int>(weather) * 8) + todState;
        if (!skyTex || cachedKey != currentKey) {
            if (skyTex) SDL_DestroyTexture(skyTex);
            skyTex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, screenW, screenH);
            cachedKey = currentKey;
            if (skyTex) {
                SDL_SetRenderTarget(renderer, skyTex);
                for (int y = 0; y < screenH; y += 4) {
                            int mouthY = headY + 22;
            static SDL_Texture* openMouthTex = nullptr;
            if (!openMouthTex) {
                const int MW = 48, MH = 36;
                SDL_Surface* ms = SDL_CreateRGBSurfaceWithFormat(0, MW, MH, 32, SDL_PIXELFORMAT_RGBA8888);
                if (ms) {
                    Uint32* px = static_cast<Uint32*>(ms->pixels);
                    float cxM = (MW - 1) * 0.5f;
                    float cyM = (MH - 1) * 0.44f;
                    for (int y = 0; y < MH; y++) {
                        for (int x = 0; x < MW; x++) {
                            float nx = (x - cxM) / 14.5f;
                            float ny = (y - cyM) / 10.5f;
                            // Classic rounded Nintendo Mii D-shaped open talking mouth
                            float topClip = (ny < -0.25f) ? (-0.25f - ny) * 3.8f : 0.0f;
                            float dist = std::sqrt(nx * nx + ny * ny) + topClip;

                            if (dist > 1.08f) {
                                px[y * MW + x] = SDL_MapRGBA(ms->format, 0, 0, 0, 0);
                                continue;
                            }

                            // Soft anti-aliased lip border
                            float aa = std::min(1.0f, (1.08f - dist) * 9.0f);
                            if (dist > 0.88f) {
                                px[y * MW + x] = SDL_MapRGBA(ms->format, 195, 138, 118, static_cast<Uint8>(aa * 220.0f));
                                continue;
                            }

                            // Deep shaded oral cavity base
                            float depth = std::max(0.0f, 1.0f - (nx * nx * 0.45f + ny * ny * 0.45f));
                            float r = 78.0f + depth * 52.0f;
                            float g = 22.0f + depth * 14.0f;
                            float b = 32.0f + depth * 18.0f;

                            // Upper Mii teeth row with soft 3D shading
                            if (ny < 0.05f && std::abs(nx) < 0.72f) {
                                float toothShade = 0.86f + 0.14f * (1.0f - nx * nx);
                                r = 248.0f * toothShade;
                                g = 246.0f * toothShade;
                                b = 242.0f * toothShade;
                            }

                            // 3D-shaded rounded tongue at bottom of mouth
                            float tx = nx / 0.62f;
                            float ty = (ny - 0.52f) / 0.48f;
                            float tDist = tx * tx + ty * ty;
                            if (tDist < 1.0f && ny > 0.12f) {
                                float tLit = 0.75f + 0.25f * (1.0f - tDist);
                                float groove = 1.0f - std::exp(-(nx * nx) * 35.0f) * 0.12f;
                                r = std::min(255.0f, 224.0f * tLit * groove);
                                g = std::min(255.0f, 96.0f * tLit * groove);
                                b = std::min(255.0f, 112.0f * tLit * groove);
                            }

                            px[y * MW + x] = SDL_MapRGBA(ms->format,
                                static_cast<Uint8>(r), static_cast<Uint8>(g), static_cast<Uint8>(b),
                                static_cast<Uint8>(aa * 255.0f));
                        }
                    }
                    openMouthTex = SDL_CreateTextureFromSurface(renderer, ms);
                    SDL_SetTextureBlendMode(openMouthTex, SDL_BLENDMODE_BLEND);
                    SDL_FreeSurface(ms);
                }
            }

            if ((expr == MiiExpr::TalkHappy && mouthOpen) || expr == MiiExpr::Surprise) {
                if (openMouthTex) {
                    int mw = (expr == MiiExpr::Surprise) ? 22 : 26;
                    int mh = (expr == MiiExpr::Surprise) ? 20 : 19;
                    SDL_Rect mDst = { headX - mw / 2, mouthY - mh / 2 + 1, mw, mh };
                    SDL_RenderCopy(renderer, openMouthTex, nullptr, &mDst);
                }
            } else if (expr == MiiExpr::TalkHappy) {
                // Half-open cheerful talking transition between syllables
                if (openMouthTex) {
                    SDL_Rect mDst = { headX - 11, mouthY - 5, 22, 11 };
                    SDL_RenderCopy(renderer, openMouthTex, nullptr, &mDst);
                }
            } else if (expr == MiiExpr::Sorrow) {
                SDL_SetRenderDrawColor(renderer, 45, 30, 30, 255);
                for (int dx = -8; dx <= 8; dx++) {
                    int dy = static_cast<int>(std::sin(dx * 0.45f) * 2.0f);
                    SDL_RenderDrawPoint(renderer, headX + dx, mouthY + dy);
                    SDL_RenderDrawPoint(renderer, headX + dx, mouthY + dy + 1);
                }
            } else {
                // Smooth curved Mii smirk (always shown when idle, sunny, or blinking!)
                SDL_SetRenderDrawColor(renderer, 35, 24, 24, 255);
                for (int dx = -9; dx <= 10; dx++) {
                    float norm = static_cast<float>(dx + 2) / 12.0f;
                    int dy = (dx > -2) ? -static_cast<int>(norm * norm * 4.5f) : 0;
                    SDL_RenderDrawPoint(renderer, headX + dx, mouthY + dy);
                    SDL_RenderDrawPoint(renderer, headX + dx, mouthY + dy + 1);
                }
            }
        }

                    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                    for (int i = 0; i < 42; i++) {
                        int sx = (i * 197 + 43) % screenW;
                        int sy = (i * 89 + 19) % (screenH - 100);
                        SDL_SetRenderDrawColor(renderer, 255, 255, 240, 195);
                        DrawFilledCircle(renderer, sx, sy, (i % 4 == 0) ? 2 : 1);
                    }
                }
                SDL_SetRenderTarget(renderer, nullptr);
            }
        }

        if (skyTex) {
            SDL_RenderCopy(renderer, skyTex, nullptr, nullptr);
        }

        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_Color cloudTop = (todState == 3) ? SDL_Color{255, 200, 155, 76}
                           : (todState == 0) ? SDL_Color{120, 150, 210, 36}
                                             : SDL_Color{255, 255, 255, 80};
        SDL_Color cloudBase = (todState == 3) ? SDL_Color{175, 105, 130, 60}
                            : (todState == 0) ? SDL_Color{60, 85, 140, 30}
                                              : SDL_Color{185, 215, 245, 62};

        for (int c = 0; c < 5; c++) {
            float speed = 9.0f + c * 4.5f;
            int cx = static_cast<int>(std::fmod(c * 310.0f + time * speed, screenW + 320.0f)) - 160;
            int cy = 75 + (c % 3) * 165;

            SDL_SetRenderDrawColor(renderer, cloudBase.r, cloudBase.g, cloudBase.b, cloudBase.a);
            DrawFilledEllipse(renderer, cx, cy + 12, 125, 28);
            DrawFilledEllipse(renderer, cx - 55, cy + 16, 75, 22);
            DrawFilledEllipse(renderer, cx + 60, cy + 16, 75, 22);

            SDL_SetRenderDrawColor(renderer, cloudTop.r, cloudTop.g, cloudTop.b, cloudTop.a);
            DrawFilledEllipse(renderer, cx - 15, cy - 4, 85, 34);
            DrawFilledEllipse(renderer, cx + 35, cy, 70, 28);
            DrawFilledEllipse(renderer, cx - 60, cy + 4, 58, 24);
        }
    }
    void RenderReporterBox(SDL_Renderer* renderer, TTF_Font* fontSmall, const SDL_Rect& box,
                           const MiiAnchorProfile& mii) {
        DrawFrostedGlassCard(renderer, box, { 24, 78, 165, 86 }, true, 20);
        SDL_RenderSetClipRect(renderer, &box);

        int cx = box.x + box.w / 2 - 12;
        int deskTopY = box.y + box.h - 32;
        int headOffY = static_cast<int>(std::round(headOffsetY));

        EnsureMiiSpritesLoaded(renderer, mii.folderName);
        MiiExpr expr = GetMiiExpression();
        SDL_Texture* activeSprite = texNeutral;
        if (expr == MiiExpr::TalkHappy && texTalk) activeSprite = texTalk;
        else if (expr == MiiExpr::Smile && texHappy) activeSprite = texHappy;
        else if (expr == MiiExpr::Surprise && texSurprised) activeSprite = texSurprised;
        else if (expr == MiiExpr::Sorrow && texWorried) activeSprite = texWorried;
        else if (expr == MiiExpr::Blink && texBlink) activeSprite = texBlink;

        if (activeSprite) {
            SDL_Rect sprDst = { box.x + 14, box.y + 24 + headOffY / 2, box.w - 28, box.h - 54 };
            SDL_RenderCopy(renderer, activeSprite, nullptr, &sprDst);
        } else {
            // 1. Balanced Medium-Build Mii Trapezoid Suit Torso
            int torsoTopY = deskTopY - 52 + headOffY / 3;
            int torsoH = 54;
            for (int row = 0; row < torsoH; row++) {
                float t = static_cast<float>(row) / torsoH;
                int halfW = static_cast<int>(22 + t * 14);
                SDL_SetRenderDrawColor(renderer, 18, 28, 52, 255);
                SDL_RenderDrawLine(renderer, cx - halfW - 1, torsoTopY + row, cx + halfW + 1, torsoTopY + row);
                SDL_SetRenderDrawColor(renderer, 30, 46, 82, 255);
                SDL_RenderDrawLine(renderer, cx - halfW + 1, torsoTopY + row, cx + halfW - 2, torsoTopY + row);
            }
            SDL_SetRenderDrawColor(renderer, 30, 46, 82, 255);
            DrawFilledCircle(renderer, cx - 21, torsoTopY + 8, 9);
            DrawFilledCircle(renderer, cx + 21, torsoTopY + 8, 9);

            // Crisp White V-Collar & Royal-Blue Tie
            SDL_SetRenderDrawColor(renderer, 246, 249, 255, 255);
            for (int row = 0; row < 24; row++) {
                int halfW = 13 - row / 2;
                SDL_RenderDrawLine(renderer, cx - halfW, torsoTopY + row, cx + halfW, torsoTopY + row);
            }
            SDL_SetRenderDrawColor(renderer, 34, 98, 218, 255);
            SDL_Rect tieKnot = { cx - 3, torsoTopY + 2, 7, 6 };
            SDL_Rect tieBody = { cx - 3, torsoTopY + 8, 6, 17 };
            SDL_RenderFillRect(renderer, &tieKnot);
            SDL_RenderFillRect(renderer, &tieBody);

            // 2. Balanced Medium Mii Oval Head (rx = 34, ry = 41) + Full Wrap-Around Hair
            int headX = cx;
            int headY = torsoTopY - 41 + headOffY;
            int headRx = 34;
            int headRy = 41;

            SDL_SetRenderDrawColor(renderer, 62, 42, 26, 255);
            DrawFilledEllipse(renderer, headX, headY - 6, headRx + 3, headRy - 2);
            SDL_SetRenderDrawColor(renderer, 82, 56, 36, 255);
            DrawFilledEllipse(renderer, headX, headY - 8, headRx + 1, headRy - 4);

            const int tuftX[5] = { -22, -11, 0, 11, 22 };
            for (int s = 0; s < 5; s++) {
                int tx = headX + tuftX[s];
                int ty = headY - headRy - 3 - (s % 2) * 2;
                SDL_SetRenderDrawColor(renderer, 62, 42, 26, 255);
                DrawFilledEllipse(renderer, tx, ty + 4, 8, 9);
                SDL_SetRenderDrawColor(renderer, 88, 62, 40, 255);
                DrawFilledEllipse(renderer, tx, ty + 3, 6, 7);
            }

            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer, 12, 18, 38, 85);
            DrawFilledEllipse(renderer, headX, headY + headRy - 1, 20, 7);

            SDL_SetRenderDrawColor(renderer, 226, 186, 154, 255);
            DrawFilledEllipse(renderer, headX - headRx, headY + 4, 5, 9);
            DrawFilledEllipse(renderer, headX + headRx, headY + 4, 5, 9);

            SDL_SetRenderDrawColor(renderer, 224, 184, 152, 255);
            DrawFilledEllipse(renderer, headX, headY + 2, headRx - 2, headRy - 1);
            SDL_SetRenderDrawColor(renderer, 252, 222, 196, 255);
            DrawFilledEllipse(renderer, headX - 1, headY, headRx - 4, headRy - 3);

            SDL_SetRenderDrawColor(renderer, 78, 54, 34, 255);
            DrawFilledEllipse(renderer, headX, headY - 29, headRx - 2, 13);
            SDL_Rect sideL = { headX - headRx + 1, headY - 24, 5, 22 };
            SDL_Rect sideR = { headX + headRx - 6, headY - 24, 5, 22 };
            SDL_RenderFillRect(renderer, &sideL);
            SDL_RenderFillRect(renderer, &sideR);

            SDL_SetRenderDrawColor(renderer, 126, 92, 62, 170);
            DrawFilledEllipse(renderer, headX - 4, headY - 33, 18, 3);

            // 3. Thick Angled Dark Eyebrows
            int eyeY = headY - 1;
            int browY = eyeY - 11;
            SDL_SetRenderDrawColor(renderer, 34, 22, 14, 255);
            for (int t = 0; t < 3; t++) {
                if (expr == MiiExpr::Surprise) {
                    SDL_RenderDrawLine(renderer, headX - 22, browY - 1 + t, headX - 9, browY - 3 + t);
                    SDL_RenderDrawLine(renderer, headX + 9, browY - 3 + t, headX + 22, browY - 1 + t);
                } else {
                    SDL_RenderDrawLine(renderer, headX - 22, browY - 2 + t, headX - 9, browY + 2 + t);
                    SDL_RenderDrawLine(renderer, headX + 9, browY + 2 + t, headX + 22, browY - 2 + t);
                }
            }
            if (expr == MiiExpr::Blink || expr == MiiExpr::TalkHappy) {
                SDL_SetRenderDrawColor(renderer, 30, 24, 24, 255);
                SDL_Rect closedL = { headX - 20, eyeY, 11, 3 };
                SDL_Rect closedR = { headX + 9, eyeY, 11, 3 };
                SDL_RenderFillRect(renderer, &closedL);
                SDL_RenderFillRect(renderer, &closedR);
            } else {
                int rx = (expr == MiiExpr::Surprise) ? 6 : 5;
                int ry = (expr == MiiExpr::Surprise) ? 7 : 6;
                SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
                DrawFilledEllipse(renderer, headX - 14, eyeY, rx, ry);
                DrawFilledEllipse(renderer, headX + 14, eyeY, rx, ry);

                SDL_SetRenderDrawColor(renderer, 26, 46, 82, 255);
                DrawFilledCircle(renderer, headX - 14, eyeY, rx - 1);
                DrawFilledCircle(renderer, headX + 14, eyeY, rx - 1);

                SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
                DrawFilledCircle(renderer, headX - 16, eyeY - 2, 2);
                DrawFilledCircle(renderer, headX + 12, eyeY - 2, 2);
            }

            SDL_Rect lensL = { headX - 25, eyeY - 7, 21, 14 };
            SDL_Rect lensR = { headX + 4,  eyeY - 7, 21, 14 };
            SDL_SetRenderDrawColor(renderer, 95, 165, 235, 82);
            SDL_RenderFillRect(renderer, &lensL);
            SDL_RenderFillRect(renderer, &lensR);

            SDL_SetRenderDrawColor(renderer, 255, 255, 255, 95);
            SDL_RenderDrawLine(renderer, lensL.x + 3, lensL.y + 10, lensL.x + 10, lensL.y + 3);
            SDL_RenderDrawLine(renderer, lensR.x + 3, lensR.y + 10, lensR.x + 10, lensR.y + 3);

            SDL_SetRenderDrawColor(renderer, 20, 22, 28, 255);
            SDL_RenderDrawRect(renderer, &lensL);
            SDL_RenderDrawRect(renderer, &lensR);
            SDL_Rect frameL2 = { lensL.x - 1, lensL.y - 1, lensL.w + 2, lensL.h + 2 };
            SDL_Rect frameR2 = { lensR.x - 1, lensR.y - 1, lensR.w + 2, lensR.h + 2 };
            SDL_RenderDrawRect(renderer, &frameL2);
            SDL_RenderDrawRect(renderer, &frameR2);

            SDL_Rect bridge = { headX - 4, eyeY - 2, 8, 3 };
            SDL_Rect armL   = { headX - headRx + 1, eyeY - 2, 9, 3 };
            SDL_Rect armR   = { headX + headRx - 10, eyeY - 2, 9, 3 };
            SDL_RenderFillRect(renderer, &bridge);
            SDL_RenderFillRect(renderer, &armL);
            SDL_RenderFillRect(renderer, &armR);

            SDL_SetRenderDrawColor(renderer, 45, 32, 26, 255);
            SDL_RenderDrawLine(renderer, headX - 1, headY + 7, headX - 3, headY + 13);
            SDL_RenderDrawLine(renderer, headX - 3, headY + 13, headX + 2, headY + 13);

            int mouthY = headY + 22;
            if ((expr == MiiExpr::TalkHappy && mouthOpen) || expr == MiiExpr::Surprise) {
                SDL_SetRenderDrawColor(renderer, 165, 48, 58, 255);
                DrawFilledEllipse(renderer, headX, mouthY, 7, 6);
                SDL_SetRenderDrawColor(renderer, 235, 115, 120, 255);
                DrawFilledEllipse(renderer, headX, mouthY + 2, 4, 2);
            } else if (expr == MiiExpr::TalkHappy || expr == MiiExpr::Smile) {
                SDL_SetRenderDrawColor(renderer, 180, 55, 65, 255);
                DrawFilledEllipse(renderer, headX, mouthY, 10, 5);
                SDL_SetRenderDrawColor(renderer, 252, 222, 196, 255);
                SDL_Rect cutTop = { headX - 11, mouthY - 6, 22, 6 };
                SDL_RenderFillRect(renderer, &cutTop);
            } else if (expr == MiiExpr::Sorrow) {
                SDL_SetRenderDrawColor(renderer, 45, 30, 30, 255);
                for (int dx = -8; dx <= 8; dx++) {
                    int dy = static_cast<int>(std::sin(dx * 0.45f) * 2.0f);
                    SDL_RenderDrawPoint(renderer, headX + dx, mouthY + dy);
                    SDL_RenderDrawPoint(renderer, headX + dx, mouthY + dy + 1);
                }
            } else {
                SDL_SetRenderDrawColor(renderer, 35, 24, 24, 255);
                for (int dx = -9; dx <= 10; dx++) {
                    float norm = static_cast<float>(dx + 2) / 12.0f;
                    int dy = (dx > -2) ? -static_cast<int>(norm * norm * 4.5f) : 0;
                    SDL_RenderDrawPoint(renderer, headX + dx, mouthY + dy);
                    SDL_RenderDrawPoint(renderer, headX + dx, mouthY + dy + 1);
                }
            }
        }
        // 6. Real TODAY-Show Style Broadcast Desk with Per-Pixel Studio Tempered Glass Shine
        int deskX = box.x + 6;
        int deskW = box.w - 12;
        int deskH = 26;

        static SDL_Texture* deskGlassTex = nullptr;
        static int cachedDeskW = 0;
        if (!deskGlassTex || cachedDeskW != deskW) {
            if (deskGlassTex) SDL_DestroyTexture(deskGlassTex);
            cachedDeskW = deskW;
            SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, deskW, deskH, 32, SDL_PIXELFORMAT_RGBA8888);
            if (s) {
                Uint32* px = static_cast<Uint32*>(s->pixels);
                float rad = 9.0f;
                for (int y = 0; y < deskH; y++) {
                    for (int x = 0; x < deskW; x++) {
                        float cxClamped = std::max(rad, std::min(static_cast<float>(deskW) - 1.0f - rad, static_cast<float>(x)));
                        float cyClamped = std::max(rad, std::min(static_cast<float>(deskH) - 1.0f - rad, static_cast<float>(y)));
                        float dist = std::sqrt((x - cxClamped) * (x - cxClamped) + (y - cyClamped) * (y - cyClamped));
                        if (dist > rad + 0.5f) {
                            px[y * deskW + x] = SDL_MapRGBA(s->format, 0, 0, 0, 0);
                            continue;
                        }
                        float edgeAA = std::min(1.0f, (rad + 0.5f - dist) * 1.4f);
                        float nx = (static_cast<float>(x) / (deskW - 1)) * 2.0f - 1.0f;
                        float curveShade = 0.72f + 0.28f * (1.0f - nx * nx);

                        float r = 18.0f * curveShade;
                        float g = 58.0f * curveShade;
                        float b = 132.0f * curveShade;

                        float topFresnel = std::exp(-static_cast<float>(y) * 0.52f) * 0.68f;
                        float diagCoord = (static_cast<float>(x) * 0.42f + static_cast<float>(y) * 1.35f) - 28.0f;
                        float softSpot = std::exp(-(diagCoord * diagCoord) / 260.0f) * 0.34f;
                        float bottomGlow = std::exp(-static_cast<float>(deskH - 1 - y) * 0.45f) * 0.26f;

                        float shine = topFresnel + softSpot;
                        r = std::min(255.0f, r + shine * 215.0f + bottomGlow * 35.0f);
                        g = std::min(255.0f, g + shine * 232.0f + bottomGlow * 145.0f);
                        b = std::min(255.0f, b + shine * 250.0f + bottomGlow * 220.0f);

                        Uint8 alpha = static_cast<Uint8>(edgeAA * (215.0f + shine * 38.0f));
                        px[y * deskW + x] = SDL_MapRGBA(s->format,
                            static_cast<Uint8>(r), static_cast<Uint8>(g), static_cast<Uint8>(b), alpha);
                    }
                }
                deskGlassTex = SDL_CreateTextureFromSurface(renderer, s);
                SDL_SetTextureBlendMode(deskGlassTex, SDL_BLENDMODE_BLEND);
                SDL_FreeSurface(s);
            }
        }

        DrawRoundedFill(renderer, { deskX + 2, deskTopY + 3, deskW - 4, deskH }, 9, { 5, 12, 30, 130 });
        if (deskGlassTex) {
            SDL_Rect deskDst = { deskX, deskTopY, deskW, deskH };
            SDL_RenderCopy(renderer, deskGlassTex, nullptr, &deskDst);
        }
        SDL_SetRenderDrawColor(renderer, 235, 52, 58, 255);
        DrawFilledCircle(renderer, deskX + 12, deskTopY + 18, 3);

        // 7. Folded Weather Newspaper Resting Cleanly ABOVE the Desk (Zero Clipping!)
        int paperW = 108;
        int paperH = 50;
        int paperX = cx - paperW / 2;
        int paperY = deskTopY - paperH + 2 + static_cast<int>(std::round(paperOffsetY));

        DrawRoundedFill(renderer, { paperX + 2, paperY + 3, paperW, paperH }, 5, { 8, 16, 36, 95 });
        DrawRoundedFill(renderer, { paperX, paperY, paperW, paperH }, 5, { 246, 243, 233, 255 });
        SDL_SetRenderDrawColor(renderer, 230, 226, 214, 255);
        SDL_Rect rightPage = { paperX + paperW / 2, paperY + 2, paperW / 2 - 2, paperH - 4 };
        SDL_RenderFillRect(renderer, &rightPage);

        SDL_SetRenderDrawColor(renderer, 175, 172, 162, 255);
        SDL_RenderDrawLine(renderer, paperX + paperW / 2, paperY + 2, paperX + paperW / 2, paperY + paperH - 2);

        SDL_SetRenderDrawColor(renderer, 34, 122, 210, 255);
        SDL_Rect masthead = { paperX + 5, paperY + 5, paperW - 10, 7 };
        SDL_RenderFillRect(renderer, &masthead);

        SDL_SetRenderDrawColor(renderer, 165, 172, 184, 255);
        for (int r = 0; r < 4; r++) {
            SDL_Rect colL = { paperX + 6, paperY + 16 + r * 8, 40, 3 };
            SDL_RenderFillRect(renderer, &colL);
        }
        SDL_SetRenderDrawColor(renderer, 85, 165, 235, 255);
        SDL_Rect photoBox = { paperX + paperW / 2 + 6, paperY + 16, 38, 25 };
        SDL_RenderFillRect(renderer, &photoBox);
        DrawWeatherIcon(renderer, (weather == WeatherType::Sunny) ? 0 : 3, isDay,
                        photoBox.x + 19, photoBox.y + 12, 6);

        SDL_SetRenderDrawColor(renderer, 224, 184, 152, 255);
        DrawFilledCircle(renderer, paperX - 3, paperY + 24, 10);
        DrawFilledCircle(renderer, paperX + paperW + 3, paperY + 24, 10);

        SDL_SetRenderDrawColor(renderer, 252, 222, 196, 255);
        DrawFilledCircle(renderer, paperX - 4, paperY + 23, 8);
        DrawFilledCircle(renderer, paperX + paperW + 2, paperY + 23, 8);

        // 8. 3D Porcelain Coffee Mug with Rising Steam Resting on Right Side of Desk
        DrawCoffeeMugWithRealSteam(renderer, box.x + box.w - 52, deskTopY + 1, time);

        DrawRoundedFill(renderer, { box.x + 12, box.y + 8, box.w - 24, 24 }, 10, { 10, 24, 58, 175 });
        DrawTextSimple(renderer, fontSmall, mii.name, box.x + box.w / 2, box.y + 10, { 255, 255, 255, 255 }, true);

        SDL_RenderSetClipRect(renderer, nullptr);
    }
};
