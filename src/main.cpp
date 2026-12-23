#include <whb/proc.h>
#include <whb/log.h>
#include <whb/sdcard.h>
#include <nn/act.h>
#include <nn/ac.h>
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
#include "trusted_roots.hpp"

struct LiveWeather {
    bool networkConnected = false;
    bool fetchSuccess = false;
    double tempF = 0.0;
    int wmoCode = 0;
    const char* description = "Unavailable";
    std::string statusText = "Weather data unavailable";
};

static size_t WriteStringCallback(void* contents, size_t size, size_t nmemb, void* userp) {
    size_t total = size * nmemb;
    static_cast<std::string*>(userp)->append(static_cast<char*>(contents), total);
    return total;
}

static bool HasNetworkAddress() {
    uint32_t address = 0;
    return nn::ac::GetAssignedAddress(&address).IsSuccess() && address != 0;
}

static const char* DescribeCurlFailure(CURLcode result) {
    if (result == CURLE_PEER_FAILED_VERIFICATION) {
        return "TLS check failed - check the Wii U date/time";
    }
    if (result == CURLE_SSL_CONNECT_ERROR) {
        return "Secure connection failed";
    }
    if (result == CURLE_COULDNT_RESOLVE_HOST) {
        return "DNS lookup failed";
    }
    if (result == CURLE_OPERATION_TIMEDOUT) {
        return "Request timed out";
    }
    if (result == CURLE_COULDNT_CONNECT) {
        return "Weather host unreachable";
    }
    return "Weather service unavailable";
}

static std::string JsonStringValue(const std::string& json, const char* key) {
    const std::string token = std::string("\"") + key + "\"";
    size_t pos = json.find(token);
    if (pos == std::string::npos) return {};
    pos = json.find(':', pos + token.size());
    if (pos == std::string::npos) return {};
    pos = json.find('"', pos + 1);
    if (pos == std::string::npos) return {};
    const size_t end = json.find('"', pos + 1);
    if (end == std::string::npos) return {};
    return json.substr(pos + 1, end - pos - 1);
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

LiveWeather FetchLiveWeather(const WeatherLocation& loc, bool networkConnected) {
    LiveWeather result;
    result.networkConnected = networkConnected;
    if (!networkConnected) {
        result.description = "No Wi-Fi network address";
        result.statusText = "Wi-Fi disconnected";
        return result;
    }

    CURL* curl = curl_easy_init();
    if (!curl) {
        result.description = "Weather request could not start";
        result.statusText = "Wi-Fi connected - request could not start";
        return result;
    }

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

    CURLcode curlResult = CURLE_OK;
    if (!ConfigureCurlTls(curl)) {
        curlResult = CURLE_SSL_CACERT_BADFILE;
    } else {
        curlResult = curl_easy_perform(curl);
    }
    long httpStatus = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpStatus);
    if (curlResult == CURLE_OK && httpStatus >= 200 && httpStatus < 300 && !response.empty()) {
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
        result.statusText = "Wi-Fi connected";
    } else {
        result.description = "Weather service unavailable";
        if (curlResult != CURLE_OK) {
            result.statusText = std::string("Wi-Fi connected - ") + DescribeCurlFailure(curlResult);
        } else if (curlResult == CURLE_OK && httpStatus >= 400) {
            result.statusText = "Wi-Fi connected - weather API returned an error";
        } else {
            result.statusText = "Wi-Fi connected - weather service unavailable";
        }
    }
    return result;
}

static bool LookupPostalCode(const std::string& postalCode, bool canada,
                             WeatherLocation* location, std::string* displayName,
                             std::string* errorMessage) {
    if (!location || !displayName || !errorMessage) return false;
    const size_t expectedLength = canada ? 6 : 5;
    if (postalCode.size() != expectedLength) {
        *errorMessage = canada ? "Enter all 6 postal-code characters." : "Enter all 5 ZIP digits.";
        return false;
    }

    for (size_t i = 0; i < postalCode.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(postalCode[i]);
        const bool valid = canada
            ? (i % 2 == 0
                ? std::strchr("ABCEGHJKLMNPRSTVXY", c) != nullptr
                : (c >= '0' && c <= '9'))
            : (c >= '0' && c <= '9');
        if (!valid) {
            *errorMessage = canada
                ? "Use letter-number-letter, then number-letter-number."
                : "A US ZIP code must contain 5 digits.";
            return false;
        }
    }

    char lookupCode[16];
    if (canada) {
        std::snprintf(lookupCode, sizeof(lookupCode), "%.3s%%20%.3s",
                      postalCode.c_str(), postalCode.c_str() + 3);
    } else {
        std::snprintf(lookupCode, sizeof(lookupCode), "%s", postalCode.c_str());
    }
    char url[192];
    std::snprintf(url, sizeof(url),
        "https://api.zippopotam.us/%s/%s", canada ? "ca" : "us", lookupCode);

    CURL* curl = curl_easy_init();
    if (!curl) {
        *errorMessage = "Could not start the postal-code request.";
        return false;
    }

    std::string response;
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteStringCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 8L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    CURLcode curlResult = CURLE_OK;
    if (!ConfigureCurlTls(curl)) {
        curlResult = CURLE_SSL_CACERT_BADFILE;
    } else {
        curlResult = curl_easy_perform(curl);
    }
    long httpStatus = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpStatus);
    curl_easy_cleanup(curl);

    if (curlResult != CURLE_OK) {
        *errorMessage = DescribeCurlFailure(curlResult);
        return false;
    }
    if (httpStatus == 404) {
        *errorMessage = "That postal code was not found.";
        return false;
    }
    if (httpStatus < 200 || httpStatus >= 300) {
        *errorMessage = "The postal-code service returned an error.";
        return false;
    }

    const std::string latitude = JsonStringValue(response, "latitude");
    const std::string longitude = JsonStringValue(response, "longitude");
    if (latitude.empty() || longitude.empty()) {
        *errorMessage = "The postal-code service returned an invalid location.";
        return false;
    }
    char* latEnd = nullptr;
    char* lonEnd = nullptr;
    const double lat = std::strtod(latitude.c_str(), &latEnd);
    const double lon = std::strtod(longitude.c_str(), &lonEnd);
    if (latEnd == latitude.c_str() || lonEnd == longitude.c_str() ||
        lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0) {
        *errorMessage = "The postal-code service returned invalid coordinates.";
        return false;
    }

    *displayName = JsonStringValue(response, "place name");
    const std::string region = JsonStringValue(response, "state abbreviation");
    if (!displayName->empty() && !region.empty()) {
        *displayName += ", " + region;
    }
    if (displayName->empty()) {
        *displayName = canada ? "Canada" : "United States";
    }
    location->countryId = canada ? 18 : 49;
    location->stateId = 0;
    location->name = displayName->c_str();
    location->lat = lat;
    location->lon = lon;
    return true;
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
    nn::ac::Initialize();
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
    FFLiMiiDataCore miiCore = {};
    uint8_t miiHeight = 64;
    uint8_t miiBuild  = 64;

    if (nn::act::GetMiiEx(&storeData, slot).IsSuccess()) {
        miiCore = storeData.data.core;
        miiHeight = miiCore.size;
        miiBuild  = miiCore.fatness;
    }
    const bool miiIsFemale = miiCore.gender != 0;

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

    NintendoMiiPresenter presenter;
    presenter.SetMiiAppearance(miiCore);
    MiiGibberishSpeaker speaker;
    LiveWeather currentWx;
    std::string currentScript;
    const bool isCanada = countryId == 18;
    WeatherLocation postalLocation = {};
    std::string postalLocationName;
    std::string postalCode;
    std::string postalMessage;
    bool postalSearchOpen = false;
    bool postalLocationActive = false;
    int postalKeySelection = 0;

    auto TriggerForecastUpdate = [&]() {
        const WeatherLocation& loc = postalLocationActive
            ? postalLocation : locations[currentLocIdx];
        currentWx = FetchLiveWeather(loc, HasNetworkAddress());

        char script[256];
        if (!currentWx.networkConnected) {
            presenter.OnWeatherChanged(WeatherType::Rainy);
            std::snprintf(script, sizeof(script),
                "No Wi-Fi connection is active. Connect to Wi-Fi, then press A to retry.");
        } else if (!currentWx.fetchSuccess) {
            presenter.OnWeatherChanged(WeatherType::PartlyCloudy);
            std::snprintf(script, sizeof(script),
                "%s. Press A to retry.", currentWx.statusText.c_str());
        } else {
            presenter.OnWeatherChanged(WeatherTypeFromWMO(currentWx.wmoCode));
            std::snprintf(script, sizeof(script),
                "Hello! Here is the forecast for %s. It is currently %.0f degrees and %s!",
                loc.name, currentWx.tempF, currentWx.description);
        }

        currentScript = script;
        speaker.StartSpeaking(currentScript, miiHeight, miiBuild, miiIsFemale);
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
            if (postalSearchOpen) {
                const int keyCount = isCanada ? 36 : 10;
                const int columns = isCanada ? 6 : 5;
                if (vpad.trigger & VPAD_BUTTON_LEFT) {
                    postalKeySelection = (postalKeySelection + keyCount - 1) % keyCount;
                } else if (vpad.trigger & VPAD_BUTTON_RIGHT) {
                    postalKeySelection = (postalKeySelection + 1) % keyCount;
                } else if (vpad.trigger & VPAD_BUTTON_UP) {
                    postalKeySelection = (postalKeySelection - columns + keyCount) % keyCount;
                } else if (vpad.trigger & VPAD_BUTTON_DOWN) {
                    postalKeySelection = (postalKeySelection + columns) % keyCount;
                } else if (vpad.trigger & VPAD_BUTTON_A) {
                    const char* keys = isCanada ? "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ" : "0123456789";
                    const size_t maxLength = isCanada ? 6 : 5;
                    if (postalCode.size() < maxLength) {
                        postalCode.push_back(keys[postalKeySelection]);
                        postalMessage.clear();
                    }
                } else if (vpad.trigger & VPAD_BUTTON_X) {
                    if (!postalCode.empty()) postalCode.pop_back();
                    postalMessage.clear();
                } else if (vpad.trigger & VPAD_BUTTON_B) {
                    postalSearchOpen = false;
                    postalMessage.clear();
                } else if (vpad.trigger & VPAD_BUTTON_Y) {
                    if (!HasNetworkAddress()) {
                        postalMessage = "Connect the Wii U to Wi-Fi before searching.";
                    } else if (LookupPostalCode(postalCode, isCanada,
                                         &postalLocation, &postalLocationName, &postalMessage)) {
                        postalLocationActive = true;
                        postalSearchOpen = false;
                        postalMessage.clear();
                        TriggerForecastUpdate();
                    }
                }
            } else if (vpad.trigger & VPAD_BUTTON_Y) {
                postalSearchOpen = true;
                postalCode.clear();
                postalMessage = isCanada
                    ? "Enter a Canadian postal code."
                    : "Enter a 5-digit US ZIP code.";
            } else if (vpad.trigger & VPAD_BUTTON_RIGHT) {
                postalLocationActive = false;
                currentLocIdx = (currentLocIdx + 1) % locations.size();
                TriggerForecastUpdate();
            } else if (vpad.trigger & VPAD_BUTTON_LEFT) {
                postalLocationActive = false;
                currentLocIdx = (currentLocIdx == 0) ? (locations.size() - 1) : (currentLocIdx - 1);
                TriggerForecastUpdate();
            } else if (vpad.trigger & VPAD_BUTTON_R) {
                postalLocationActive = false;
                currentLocIdx = (currentLocIdx + 10) % locations.size();
                TriggerForecastUpdate();
            } else if (vpad.trigger & VPAD_BUTTON_L) {
                postalLocationActive = false;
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
        presenter.RenderScene(renderer, 1280, 720);

        // Top Translucent Header Bar
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, 8, 20, 52, 180);
        SDL_Rect topBar = { 0, 0, 1280, 88 };
        SDL_RenderFillRect(renderer, &topBar);

        const WeatherLocation& loc = postalLocationActive
            ? postalLocation : locations[currentLocIdx];
        DrawText(renderer, fontLarge, loc.name, 36, 16, {255, 255, 255, 255});

        char statusLine[128];
        if (!currentWx.networkConnected) {
            std::snprintf(statusLine, sizeof(statusLine), "%s", currentWx.statusText.c_str());
            DrawText(renderer, fontMedium, statusLine, 36, 54, {255, 110, 110, 255});
        } else if (currentWx.fetchSuccess) {
            std::snprintf(statusLine, sizeof(statusLine), "%.0f F  |  %s  |  Reporter: %s",
                currentWx.tempF, currentWx.description, miiName);
            DrawText(renderer, fontMedium, statusLine, 36, 54, {165, 220, 255, 255});
        } else {
            DrawText(renderer, fontMedium, currentWx.statusText, 36, 54,
                     {255, 215, 110, 255});
        }

        // Bottom Subtitle & Controls Bar
        SDL_SetRenderDrawColor(renderer, 8, 20, 52, 200);
        SDL_Rect bottomBar = { 40, 622, 1200, 78 };
        SDL_RenderFillRect(renderer, &bottomBar);

        DrawText(renderer, fontMedium, currentScript, 640, 632, {255, 255, 255, 255}, true);
        DrawText(renderer, fontSmall, "[Left/Right] Change location   [L/R] Skip 10   [A] Refresh   [Y] ZIP/postal search",
                 640, 670, {180, 205, 240, 255}, true);

        if (postalSearchOpen) {
            SDL_SetRenderDrawColor(renderer, 4, 12, 30, 235);
            SDL_Rect panel = { 330, 155, 620, 420 };
            SDL_RenderFillRect(renderer, &panel);
            DrawText(renderer, fontLarge, isCanada ? "Find by postal code" : "Find by ZIP code",
                     640, 178, {255, 255, 255, 255}, true);
            DrawText(renderer, fontMedium, postalCode.empty() ? "------" : postalCode,
                     640, 226, {135, 220, 255, 255}, true);

            const char* keys = isCanada ? "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ" : "0123456789";
            const int keyCount = isCanada ? 36 : 10;
            const int columns = isCanada ? 6 : 5;
            const int keyWidth = isCanada ? 66 : 82;
            const int gap = 8;
            const int gridWidth = columns * keyWidth + (columns - 1) * gap;
            const int gridX = (1280 - gridWidth) / 2;
            const int gridY = 280;
            for (int i = 0; i < keyCount; ++i) {
                const int x = gridX + (i % columns) * (keyWidth + gap);
                const int y = gridY + (i / columns) * 32;
                SDL_Rect keyRect = { x, y, keyWidth, 28 };
                if (i == postalKeySelection) {
                    SDL_SetRenderDrawColor(renderer, 35, 150, 215, 255);
                } else {
                    SDL_SetRenderDrawColor(renderer, 32, 50, 76, 255);
                }
                SDL_RenderFillRect(renderer, &keyRect);
                char keyText[2] = { keys[i], '\0' };
                DrawText(renderer, fontMedium, keyText, x + keyWidth / 2, y + 2,
                         {255, 255, 255, 255}, true);
            }
            DrawText(renderer, fontSmall, "A: add   X: delete   Y: search   B: cancel",
                     640, 485, {205, 220, 242, 255}, true);
            if (!postalMessage.empty()) {
                DrawText(renderer, fontSmall, postalMessage, 640, 515,
                         {255, 180, 145, 255}, true);
            }
        }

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
    nn::ac::Finalize();
    nn::act::Finalize();
    WHBUnmountSdCard();
    WHBProcShutdown();
    return 0;
}
