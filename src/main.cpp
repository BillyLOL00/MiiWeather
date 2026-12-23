#include <whb/proc.h>
#include <whb/log.h>
#include <whb/sdcard.h>
#include <nn/act.h>
#include <nn/ffl/miidata.h>
#include <vpad/input.h>
#include <coreinit/memory.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>

#include <SDL2/SDL.h>
#include <SDL2/SDL_mixer.h>
#include <SDL2/SDL_ttf.h>
#include <curl/curl.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "locations.hpp"
#include "mii_voice.hpp"
#include "nintendo_mii_presenter.hpp"

struct LiveWeather {
    bool isOnline = false;
    bool fetchSuccess = false;
    double tempF = 0.0;
    int wmoCode = 0;
    const char* description = "Unavailable";
};

static size_t WriteStringCallback(void* contents, size_t size, size_t nmemb, void* userp) {
    size_t total = size * nmemb;
    static_cast<std::string*>(userp)->append(static_cast<char*>(contents), total);
    return total;
}

static std::string MiiNameToUtf8(const int16_t* name, size_t length) {
    std::string result;
    for (size_t i = 0; i < length && name[i] != 0; ++i) {
        uint32_t codePoint = static_cast<uint16_t>(name[i]);
        if (codePoint >= 0xD800 && codePoint <= 0xDBFF && i + 1 < length) {
            uint32_t low = static_cast<uint16_t>(name[i + 1]);
            if (low >= 0xDC00 && low <= 0xDFFF) {
                codePoint = 0x10000 + ((codePoint - 0xD800) << 10) + (low - 0xDC00);
                ++i;
            } else {
                codePoint = 0xFFFD;
            }
        } else if (codePoint >= 0xDC00 && codePoint <= 0xDFFF) {
            codePoint = 0xFFFD;
        }

        if (codePoint <= 0x7F) {
            result.push_back(static_cast<char>(codePoint));
        } else if (codePoint <= 0x7FF) {
            result.push_back(static_cast<char>(0xC0 | (codePoint >> 6)));
            result.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
        } else if (codePoint <= 0xFFFF) {
            result.push_back(static_cast<char>(0xE0 | (codePoint >> 12)));
            result.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F)));
            result.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
        } else {
            result.push_back(static_cast<char>(0xF0 | (codePoint >> 18)));
            result.push_back(static_cast<char>(0x80 | ((codePoint >> 12) & 0x3F)));
            result.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F)));
            result.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
        }
    }
    return result;
}

static const char* DescribeWMOCode(int code) {
    if (code == 0) return "clear and sunny";
    if (code == 1 || code == 2) return "partly cloudy";
    if (code == 3) return "overcast";
    if (code >= 45 && code <= 48) return "foggy";
    if (code >= 51 && code <= 67) return "rainy";
    if (code >= 71 && code <= 77) return "snowy";
    if (code >= 80 && code <= 82) return "having rain showers";
    if (code >= 95) return "stormy with thunder";
    return "mild";
}

// Checks whether the Wii U can reach the internet.
bool HasActiveInternetConnection() {
    CURL* curl = curl_easy_init();
    if (!curl) return false;

    curl_easy_setopt(curl, CURLOPT_URL, "https://open-meteo.com");
    curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 3L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 4L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

    CURLcode res = curl_easy_perform(curl);
    curl_easy_cleanup(curl);
    return (res == CURLE_OK);
}

// Fetches live weather from Open-Meteo only when an active internet connection exists
LiveWeather FetchLiveWeather(const WeatherLocation& loc) {
    LiveWeather result;
    result.isOnline = HasActiveInternetConnection();
    if (!result.isOnline) {
        result.description = "No Internet Connection";
        return result;
    }

    CURL* curl = curl_easy_init();
    if (!curl) return result;

    char url[256];
    std::snprintf(url, sizeof(url),
        "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
        "&current=temperature_2m,weather_code&temperature_unit=fahrenheit",
        loc.lat, loc.lon);

    std::string response;
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteStringCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 4L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 6L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

    if (curl_easy_perform(curl) == CURLE_OK && !response.empty()) {
        size_t curPos = response.find("\"current\"");
        if (curPos != std::string::npos) {
            size_t tempPos = response.find("\"temperature_2m\":", curPos);
            if (tempPos != std::string::npos) {
                result.tempF = std::atof(response.c_str() + tempPos + 17);
                result.fetchSuccess = true;
            }
            size_t codePos = response.find("\"weather_code\":", curPos);
            if (codePos != std::string::npos) {
                result.wmoCode = std::atoi(response.c_str() + codePos + 15);
            }
        }
    }
    curl_easy_cleanup(curl);

    if (result.fetchSuccess) {
        result.description = DescribeWMOCode(result.wmoCode);
    } else {
        result.description = "Weather service unreachable";
    }
    return result;
}

void DrawText(SDL_Renderer* renderer, TTF_Font* font, const std::string& text,
              int x, int y, SDL_Color color, bool center = false) {
    if (!font || text.empty()) return;
    SDL_Surface* surf = TTF_RenderUTF8_Blended(font, text.c_str(), color);
    if (!surf) return;
    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer, surf);
    if (tex) {
        SDL_Rect dst = { center ? (x - surf->w / 2) : x, y, surf->w, surf->h };
        SDL_RenderCopy(renderer, tex, nullptr, &dst);
        SDL_DestroyTexture(tex);
    }
    SDL_FreeSurface(surf);
}
int main(int argc, char** argv) {
    WHBProcInit();
    WHBMountSdCard();
    nn::act::Initialize();
    curl_global_init(CURL_GLOBAL_DEFAULT);

    // Read active Mii attributes & NNID/PNID Country/State preference
    nn::act::SlotNo slot = nn::act::GetSlotNo();
    int16_t miiNameUtf16[nn::act::MiiNameSize] = {};
    std::string miiName = "Mii";
    if (nn::act::GetMiiNameEx(miiNameUtf16, slot).IsSuccess()) {
        std::string activeMiiName = MiiNameToUtf8(miiNameUtf16, nn::act::MiiNameSize);
        if (!activeMiiName.empty()) {
            miiName = activeMiiName;
        }
    }

    FFLStoreData storeData;
    uint8_t miiHeight = 64;
    uint8_t miiBuild  = 64;
    uint8_t favColor  = 0;

    if (nn::act::GetMiiEx(&storeData, slot).IsSuccess()) {
        const uint8_t* raw = reinterpret_cast<const uint8_t*>(&storeData);
        miiHeight = raw[0x1E];
        miiBuild  = raw[0x1F];
        favColor  = (raw[0x18] >> 1) & 0x0F;
    }

    nn::act::SimpleAddressId addrId = 0;
    uint16_t countryId = 49; // Default: United States
    uint16_t stateId   = 48; // Default: Texas
    if (nn::act::GetSimpleAddressId(&addrId, slot).IsSuccess() && addrId != 0) {
        countryId = (addrId >> 16) & 0xFFFF;
        stateId   = addrId & 0xFFFF;
    }

    const auto& locations = GetWeatherLocations();
    size_t currentLocIdx = FindLocationIndexByNNID(countryId, stateId);

    // Initialize SDL2 Video, Audio (with MP3 support), and built-in Wii U System Font
    SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO);
    Mix_Init(MIX_INIT_MP3);
    TTF_Init();
    SDL_Window* window = SDL_CreateWindow("MiiWeather",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 720, 0);
    SDL_Renderer* renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    Mix_OpenAudio(22050, AUDIO_S16SYS, 1, 1024);

    // Load & loop background music from sd:/wiiu/apps/MiiWeather/background.mp3
    std::string sdRoot = WHBGetSdCardMountPath();
    std::string bgmPath = sdRoot + "/wiiu/apps/MiiWeather/background.mp3";
    Mix_Music* bgm = Mix_LoadMUS(bgmPath.c_str());
    const int bgmVolumeNormal = 64; // ~50% volume during idle
    const int bgmVolumeDucked = 22; // Lowered smoothly while Mii is reading forecast
    if (bgm) {
        Mix_VolumeMusic(bgmVolumeNormal);
        Mix_PlayMusic(bgm, -1); // -1 = infinite loop
    }

    void* fontData = nullptr;
    uint32_t fontSize = 0;
    TTF_Font* fontLarge  = nullptr;
    TTF_Font* fontMedium = nullptr;
    TTF_Font* fontSmall  = nullptr;
    if (OSGetSharedData(OS_SHAREDDATATYPE_FONT_STANDARD, 0, &fontData, &fontSize) && fontData) {
        fontLarge  = TTF_OpenFontRW(SDL_RWFromConstMem(fontData, fontSize), 1, 34);
        fontMedium = TTF_OpenFontRW(SDL_RWFromConstMem(fontData, fontSize), 1, 24);
        fontSmall  = TTF_OpenFontRW(SDL_RWFromConstMem(fontData, fontSize), 1, 18);
    }

    const SDL_Color shirtPalette[12] = {
        {215, 45, 45, 255}, {235, 115, 35, 255}, {235, 200, 40, 255}, {125, 195, 55, 255},
        {40, 145, 65, 255}, {45, 115, 215, 255}, {85, 185, 235, 255}, {235, 125, 175, 255},
        {135, 65, 185, 255}, {125, 75, 45, 255}, {235, 235, 235, 255}, {45, 45, 50, 255}
    };
    SDL_Color miiSkin  = { 248, 208, 176, 255 };
    SDL_Color miiShirt = shirtPalette[favColor % 12];

    NintendoMiiPresenter presenter;
    MiiGibberishSpeaker speaker;
    LiveWeather currentWx;
    std::string currentScript;

    auto TriggerForecastUpdate = [&]() {
        const WeatherLocation& loc = locations[currentLocIdx];
        currentWx = FetchLiveWeather(loc);

        char script[256];
        if (!currentWx.isOnline) {
            presenter.OnWeatherChanged(WeatherType::Rainy);
            std::snprintf(script, sizeof(script),
                "Oops! There is no active internet connection. Please connect your Wii U to Wi-Fi and press A!");
        } else if (!currentWx.fetchSuccess) {
            presenter.OnWeatherChanged(WeatherType::PartlyCloudy);
            std::snprintf(script, sizeof(script),
                "Hmm, I could not reach the weather report for %s right now. Press A to try again!",
                loc.name);
        } else {
            presenter.OnWeatherChanged(WeatherTypeFromWMO(currentWx.wmoCode));
            std::snprintf(script, sizeof(script),
                "Hello! Here is the forecast for %s. It is currently %.0f degrees and %s!",
                loc.name, currentWx.tempF, currentWx.description);
        }

        currentScript = script;
        speaker.StartSpeaking(currentScript, miiHeight, miiBuild);
    };

    TriggerForecastUpdate();

    VPADStatus vpad;
    VPADReadError vpadErr;
    Uint64 lastCounter = SDL_GetPerformanceCounter();

    while (WHBProcIsRunning()) {
        Uint64 now = SDL_GetPerformanceCounter();
        float dt = static_cast<float>(now - lastCounter) / static_cast<float>(SDL_GetPerformanceFrequency());
        if (dt > 0.05f) dt = 0.05f;
        lastCounter = now;

        if (VPADRead(VPAD_CHAN_0, &vpad, 1, &vpadErr) > 0 && vpadErr == VPAD_READ_SUCCESS) {
            if (vpad.trigger & VPAD_BUTTON_RIGHT) {
                currentLocIdx = (currentLocIdx + 1) % locations.size();
                TriggerForecastUpdate();
            } else if (vpad.trigger & VPAD_BUTTON_LEFT) {
                currentLocIdx = (currentLocIdx == 0) ? (locations.size() - 1) : (currentLocIdx - 1);
                TriggerForecastUpdate();
            } else if (vpad.trigger & VPAD_BUTTON_R) {
                currentLocIdx = (currentLocIdx + 10) % locations.size();
                TriggerForecastUpdate();
            } else if (vpad.trigger & VPAD_BUTTON_L) {
                currentLocIdx = (currentLocIdx + locations.size() - 10) % locations.size();
                TriggerForecastUpdate();
            } else if (vpad.trigger & VPAD_BUTTON_A) {
                TriggerForecastUpdate();
            }
        }

        speaker.Update();
        presenter.isTalking = speaker.IsSpeaking();
        presenter.mouthOpen = speaker.IsMouthOpen();
        presenter.Update(dt);

        // Duck background music volume gently while Mii is talking
        if (bgm) {
            Mix_VolumeMusic(presenter.isTalking ? bgmVolumeDucked : bgmVolumeNormal);
        }

        // Render Scene + Forecast Channel UI Overlays
        SDL_SetRenderDrawColor(renderer, 10, 32, 85, 255);
        SDL_RenderClear(renderer);
        presenter.RenderScene(renderer, 1280, 720, miiSkin, miiShirt);

        // Top Translucent Header Bar
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, 8, 20, 52, 180);
        SDL_Rect topBar = { 0, 0, 1280, 88 };
        SDL_RenderFillRect(renderer, &topBar);

        const WeatherLocation& loc = locations[currentLocIdx];
        DrawText(renderer, fontLarge, loc.name, 36, 16, {255, 255, 255, 255});

        char statusLine[128];
        if (!currentWx.isOnline) {
            std::snprintf(statusLine, sizeof(statusLine), "OFFLINE - No Active Internet Connection");
            DrawText(renderer, fontMedium, statusLine, 36, 54, {255, 110, 110, 255});
        } else if (currentWx.fetchSuccess) {
            std::snprintf(statusLine, sizeof(statusLine), "%.0f F  |  %s  |  Reporter: %s",
                currentWx.tempF, currentWx.description, miiName);
            DrawText(renderer, fontMedium, statusLine, 36, 54, {165, 220, 255, 255});
        } else {
            DrawText(renderer, fontMedium, "Online - Press A to retry forecast", 36, 54, {255, 215, 110, 255});
        }

        // Bottom Subtitle & Controls Bar
        SDL_SetRenderDrawColor(renderer, 8, 20, 52, 200);
        SDL_Rect bottomBar = { 40, 622, 1200, 78 };
        SDL_RenderFillRect(renderer, &bottomBar);

        DrawText(renderer, fontMedium, currentScript, 640, 632, {255, 255, 255, 255}, true);
        DrawText(renderer, fontSmall, "[D-Pad Left/Right] Change State/Country   [L/R] Skip 10   [A] Refresh   [HOME] Exit",
                 640, 670, {180, 205, 240, 255}, true);

        SDL_RenderPresent(renderer);
    }

    speaker.Stop();
    if (bgm) {
        Mix_HaltMusic();
        Mix_FreeMusic(bgm);
    }
    if (fontLarge)  TTF_CloseFont(fontLarge);
    if (fontMedium) TTF_CloseFont(fontMedium);
    if (fontSmall)  TTF_CloseFont(fontSmall);
    TTF_Quit();
    Mix_CloseAudio();
    Mix_Quit();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    curl_global_cleanup();
    nn::act::Finalize();
    WHBUnmountSdCard();
    WHBProcShutdown();
    return 0;
}
