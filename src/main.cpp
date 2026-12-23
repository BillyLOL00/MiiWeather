#include <whb/proc.h>
#include <whb/sdcard.h>
#include <nn/act.h>
#include <nn/ac.h>
#include <nn/swkbd.h>
#include <vpad/input.h>
#include <coreinit/memory.h>
#include <coreinit/time.h>

#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_mixer.h>
#include <SDL2/SDL_ttf.h>
#include <curl/curl.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include "locations.hpp"
#include "mii_voice.hpp"
#include "nintendo_mii_presenter.hpp"

struct LiveWeather {
    bool isOnline = false;
    bool fetchSuccess = false;
    double tempF = 0.0;
    int wmoCode = 0;
    bool isDay = true;
    std::string description = "Unavailable";
    std::vector<DailyForecast> daily;
};

static size_t WriteStringCallback(void* contents, size_t size, size_t nmemb, void* userp) {
    size_t total = size * nmemb;
    static_cast<std::string*>(userp)->append(static_cast<char*>(contents), total);
    return total;
}

static std::string DescribeWMOCode(int code, bool isDay) {
    if (code == 0) return isDay ? "clear and sunny" : "clear";
    if (code == 1 || code == 2) return "partly cloudy";
    if (code == 3) return "overcast";
    if (code >= 45 && code <= 48) return "foggy";
    if (code >= 51 && code <= 67) return "rainy";
    if (code >= 71 && code <= 77) return "snowy";
    if (code >= 80 && code <= 82) return "having rain showers";
    if (code >= 95) return "stormy with thunder";
    return "mild";
}

static std::string DayNameFromISO(const std::string& isoDate, int index) {
    if (index == 0) return "TODAY";
    int y = 0, m = 0, d = 0;
    if (std::sscanf(isoDate.c_str(), "%d-%d-%d", &y, &m, &d) == 3) {
        std::tm tmVal{};
        tmVal.tm_year = y - 1900;
        tmVal.tm_mon = m - 1;
        tmVal.tm_mday = d;
        std::mktime(&tmVal);
        const char* names[7] = { "SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT" };
        if (tmVal.tm_wday >= 0 && tmVal.tm_wday < 7) return names[tmVal.tm_wday];
    }
    return "DAY";
}

static std::vector<int> ParseIntArray(const std::string& json, const std::string& key, size_t startPos) {
    std::vector<int> out;
    size_t kPos = json.find(key, startPos);
    if (kPos == std::string::npos) return out;
    size_t bStart = json.find('[', kPos);
    size_t bEnd = json.find(']', bStart);
    if (bStart == std::string::npos || bEnd == std::string::npos) return out;

    std::string sub = json.substr(bStart + 1, bEnd - bStart - 1);
    const char* p = sub.c_str();
    while (*p) {
        while (*p && (*p == ' ' || *p == ',')) p++;
        if (!*p) break;
        out.push_back(static_cast<int>(std::round(std::strtod(p, const_cast<char**>(&p)))));
    }
    return out;
}

static std::vector<std::string> ParseStringArray(const std::string& json, const std::string& key, size_t startPos) {
    std::vector<std::string> out;
    size_t kPos = json.find(key, startPos);
    if (kPos == std::string::npos) return out;
    size_t bStart = json.find('[', kPos);
    size_t bEnd = json.find(']', bStart);
    if (bStart == std::string::npos || bEnd == std::string::npos) return out;

    size_t pos = bStart + 1;
    while (pos < bEnd) {
        size_t q1 = json.find('"', pos);
        if (q1 == std::string::npos || q1 >= bEnd) break;
        size_t q2 = json.find('"', q1 + 1);
        if (q2 == std::string::npos || q2 >= bEnd) break;
        out.push_back(json.substr(q1 + 1, q2 - q1 - 1));
        pos = q2 + 1;
    }
    return out;
} bool HasActiveInternetConnection() {
    bool connected = false;
    if (nn::ac::IsApplicationConnected(&connected).IsFailure() || !connected) {
        return false;
    }

    CURL* curl = curl_easy_init();
    if (!curl) return false;

    curl_easy_setopt(curl, CURLOPT_URL, "https://open-meteo.com");
    curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 3L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 4L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

    CURLcode res = curl_easy_perform(curl);
    curl_easy_cleanup(curl);
    return (res == CURLE_OK);
}

LiveWeather FetchLiveWeather(double lat, double lon) {
    LiveWeather result;
    result.isOnline = HasActiveInternetConnection();
    if (!result.isOnline) {
        result.description = "No Internet Connection";
        return result;
    }

    CURL* curl = curl_easy_init();
    if (!curl) return result;

    char url[512];
    std::snprintf(url, sizeof(url),
        "https://open-meteo.com"
        "&current=temperature_2m,weather_code,is_day"
        "&daily=weather_code,temperature_2m_max,temperature_2m_min"
        "&temperature_unit=fahrenheit&timezone=auto",
        lat, lon);

    std::string response;
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteStringCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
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
            size_t dayPos = response.find("\"is_day\":", curPos);
            if (dayPos != std::string::npos) {
                result.isDay = (std::atoi(response.c_str() + dayPos + 9) != 0);
            }
        }

        size_t dailyPos = response.find("\"daily\"");
        if (dailyPos != std::string::npos) {
            auto times = ParseStringArray(response, "\"time\":", dailyPos);
            auto codes = ParseIntArray(response, "\"weather_code\":", dailyPos);
            auto highs = ParseIntArray(response, "\"temperature_2m_max\":", dailyPos);
            auto lows  = ParseIntArray(response, "\"temperature_2m_min\":", dailyPos);

            size_t count = std::min({ times.size(), codes.size(), highs.size(), lows.size(), size_t(7) });
            for (size_t i = 0; i < count; i++) {
                DailyForecast df;
                df.dayName = DayNameFromISO(times[i], static_cast<int>(i));
                df.wmoCode = codes[i];
                df.highF = highs[i];
                df.lowF = lows[i];
                result.daily.push_back(df);
            }
        }
    }
    curl_easy_cleanup(curl);

    if (result.fetchSuccess) {
        result.description = DescribeWMOCode(result.wmoCode, result.isDay);
    } else {
        result.description = "Weather service unreachable";
    }
    return result;
}

static bool SearchLocationByQuery(const std::string& query, std::string& outName, double& outLat, double& outLon) {
    if (query.empty()) return false;
    CURL* curl = curl_easy_init();
    if (!curl) return false;

    char* escaped = curl_easy_escape(curl, query.c_str(), static_cast<int>(query.size()));
    char url[512];
    std::snprintf(url, sizeof(url),
        "https://open-meteo.com",
        escaped ? escaped : "");
    if (escaped) curl_free(escaped);

    std::string response;
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteStringCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 4L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 6L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

    bool ok = false;
    if (curl_easy_perform(curl) == CURLE_OK && !response.empty()) {
        size_t resPos = response.find("\"results\"");
        if (resPos != std::string::npos) {
            size_t nPos = response.find("\"name\":\"", resPos);
            size_t latPos = response.find("\"latitude\":", resPos);
            size_t lonPos = response.find("\"longitude\":", resPos);
            if (nPos != std::string::npos && latPos != std::string::npos && lonPos != std::string::npos) {
                size_t nEnd = response.find('"', nPos + 8);
                std::string city = (nEnd != std::string::npos) ? response.substr(nPos + 8, nEnd - (nPos + 8)) : query;
                std::string admin;
                size_t aPos = response.find("\"admin1\":\"", resPos);
                if (aPos != std::string::npos) {
                    size_t aEnd = response.find('"', aPos + 10);
                    if (aEnd != std::string::npos) admin = response.substr(aPos + 10, aEnd - (aPos + 10));
                }
                outName = admin.empty() ? city : (city + ", " + admin);
                outLat = std::atof(response.c_str() + latPos + 11);
                outLon = std::atof(response.c_str() + lonPos + 12);
                ok = true;
            }
        }
    }
    curl_easy_cleanup(curl);
    return ok;
}

static std::string OpenWiiUKeyboard(const char16_t* hintText) {
    nn::swkbd::CreateArg createArg{};
    createArg.regionType = nn::swkbd::RegionType::USA;
    createArg.workMemory = std::malloc(nn::swkbd::GetWorkMemorySize(0));
    if (!createArg.workMemory) return "";

    if (!nn::swkbd::Create(createArg)) {
        std::free(createArg.workMemory);
        return "";
    }

    nn::swkbd::AppearArg appearArg{};
    appearArg.keyboardArg.configArg.languageType = nn::swkbd::LanguageType::English;
    appearArg.inputFormArg.hintText = hintText;
    appearArg.inputFormArg.maxTextLength = 32;
    nn::swkbd::AppearInputForm(appearArg);

    while (WHBProcIsRunning()) {
        VPADStatus vpad{};
        VPADReadError err;
        VPADRead(VPAD_CHAN_0, &vpad, 1, &err);

        nn::swkbd::ControllerInfo info{};
        info.vpad = &vpad;
        nn::swkbd::Calc(info);

        if (nn::swkbd::IsDecideOkButton(nullptr)) {
            const char16_t* res16 = nn::swkbd::GetInputFormString();
            std::string utf8;
            if (res16) {
                for (size_t i = 0; res16[i] != 0; i++) {
                    if (res16[i] < 0x80) utf8.push_back(static_cast<char>(res16[i]));
                }
            }
            nn::swkbd::DisappearInputForm();
            nn::swkbd::Destroy();
            std::free(createArg.workMemory);
            return utf8;
        }
        if (nn::swkbd::IsDecideCancelButton(nullptr)) {
            nn::swkbd::DisappearInputForm();
            nn::swkbd::Destroy();
            std::free(createArg.workMemory);
            return "";
        }
        nn::swkbd::CalcSubThreadFont();
        nn::swkbd::CalcSubThreadPredict();
    }

    nn::swkbd::Destroy();
    std::free(createArg.workMemory);
    return "";
}
int main(int argc, char** argv) {
    WHBProcInit();
    WHBMountSdCard();
    nn::ac::Initialize();
    nn::act::Initialize();
    curl_global_init(CURL_GLOBAL_DEFAULT);

    nn::act::SlotNo slot = nn::act::GetSlotNo();
    nn::act::SlotNo slot = nn::act::GetSlotNo();
    int16_t rawMiiName[nn::act::MiiNameSize]{};
    std::string userMiiName = "Mii";
    if (nn::act::GetMiiNameEx(rawMiiName, slot).IsSuccess()) {
        std::string parsed;
        for (size_t i = 0; i < nn::act::MiiNameSize && rawMiiName[i] != 0; i++) {
            if (rawMiiName[i] > 0 && rawMiiName[i] < 0x80) {
                parsed.push_back(static_cast<char>(rawMiiName[i]));
            }
        }
        if (!parsed.empty()) userMiiName = parsed;
    }

    uint8_t userHeight = 64;
    uint8_t userBuild  = 64;
    uint8_t favColor   = 5;
    uint8_t storeBuf[0x60]{};
    if (nn::act::GetMiiEx(reinterpret_cast<FFLStoreData*>(storeBuf), slot).IsSuccess()) {
        userHeight = storeBuf[0x1E];
        userBuild  = storeBuf[0x1F];
        favColor   = (storeBuf[0x18] >> 1) & 0x0F;
    }

    nn::act::SimpleAddressId addrId = 0;
    uint16_t countryId = 49;
    uint16_t stateId   = 48;
    if (nn::act::GetSimpleAddressId(&addrId, slot).IsSuccess() && addrId != 0) {
        countryId = (addrId >> 16) & 0xFFFF;
        stateId   = addrId & 0xFFFF;
    } 
    
    size_t currentLocIdx = FindLocationIndexByNNID(countryId, stateId);
    bool useCustomLoc = false;
    std::string customLocName = locations[currentLocIdx].name;
    double customLat = locations[currentLocIdx].lat;
    double customLon = locations[currentLocIdx].lon;

    SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO);
    IMG_Init(IMG_INIT_PNG);
    Mix_Init(MIX_INIT_MP3);
    TTF_Init();

    SDL_Window* window = SDL_CreateWindow("MiiWeather",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 720, 0);
    SDL_Renderer* renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    Mix_OpenAudio(22050, AUDIO_S16SYS, 1, 1024);

    // Load bundled repo asset (Assets/audio/bgm.mp3 -> fs:/vol/content/audio/bgm.mp3)
    Mix_Music* bgm = Mix_LoadMUS("fs:/vol/content/audio/bgm.mp3");
    if (!bgm) bgm = Mix_LoadMUS("Assets/audio/bgm.mp3");
    if (!bgm) bgm = Mix_LoadMUS("assets/audio/bgm.mp3");

    float currentBgmVol = 80.0f;
    const float bgmVolNormal = 88.0f; // Full pleasant level when idle
    const float bgmVolDucked = 22.0f; // Faded smoothly while Mii speaks
    if (bgm) {
        Mix_VolumeMusic(static_cast<int>(currentBgmVol));
        Mix_PlayMusic(bgm, -1);
    }

    void* fontData = nullptr;
    uint32_t fontSize = 0;
    TTF_Font* fontLarge  = nullptr;
    TTF_Font* fontMedium = nullptr;
    TTF_Font* fontSmall  = nullptr;
    TTF_Font* fontTiny   = nullptr;
    if (OSGetSharedData(OS_SHAREDDATATYPE_FONT_STANDARD, 0, &fontData, &fontSize) && fontData) {
        fontLarge  = TTF_OpenFontRW(SDL_RWFromConstMem(fontData, fontSize), 1, 32);
        fontMedium = TTF_OpenFontRW(SDL_RWFromConstMem(fontData, fontSize), 1, 22);
        fontSmall  = TTF_OpenFontRW(SDL_RWFromConstMem(fontData, fontSize), 1, 17);
        fontTiny   = TTF_OpenFontRW(SDL_RWFromConstMem(fontData, fontSize), 1, 14);
    }

    const SDL_Color shirtPalette[12] = {
        {215, 45, 45, 255}, {235, 115, 35, 255}, {235, 200, 40, 255}, {125, 195, 55, 255},
        {40, 145, 65, 255}, {45, 115, 215, 255}, {85, 185, 235, 255}, {235, 125, 175, 255},
        {135, 65, 185, 255}, {125, 75, 45, 255}, {55, 65, 85, 255}, {45, 45, 50, 255}
    };

    std::vector<MiiAnchorProfile> anchors = {
        { std::string(userMiiName), "user", {248, 208, 176, 255}, {72, 48, 32, 255}, shirtPalette[favColor % 12], {220, 50, 55, 255}, userHeight, userBuild, 0 },
        { "Matt", "matt", {132, 84, 56, 255}, {30, 28, 30, 255}, {225, 115, 30, 255}, {40, 95, 195, 255}, 82, 85, 1 },
        { "Nikki", "nikki", {252, 222, 198, 255}, {52, 38, 30, 255}, {215, 65, 120, 255}, {245, 210, 60, 255}, 52, 48, 2 },
        { "Guest B", "guest_b", {238, 192, 158, 255}, {155, 105, 48, 255}, {42, 135, 85, 255}, {225, 75, 45, 255}, 70, 62, 0 }
    };
    size_t currentAnchorIdx = 0;

    NintendoMiiPresenter presenter;
    MiiGibberishSpeaker speaker;
    LiveWeather currentWx;
    std::string currentScript;
    float tickerScrollX = 0.0f;

    auto RunLoadingFrames = [&](const std::string& msg, float minSeconds) {
        float elapsed = 0.0f;
        Uint64 prev = SDL_GetPerformanceCounter();
        while (WHBProcIsRunning() && elapsed < minSeconds) {
            Uint64 now = SDL_GetPerformanceCounter();
            float dt = static_cast<float>(now - prev) / static_cast<float>(SDL_GetPerformanceFrequency());
            prev = now;
            elapsed += dt;
            presenter.RenderLoadingScreen(renderer, fontMedium, fontSmall, 1280, 720, elapsed, msg);
            SDL_RenderPresent(renderer);
        }
    };

    auto TriggerForecastUpdate = [&](bool showLoader = true) {
        std::string activeName = useCustomLoc ? customLocName : locations[currentLocIdx].name;
        double activeLat = useCustomLoc ? customLat : locations[currentLocIdx].lat;
        double activeLon = useCustomLoc ? customLon : locations[currentLocIdx].lon;

        if (showLoader) {
            RunLoadingFrames("Connecting to Weather Forecast...", 0.75f);
        }

        currentWx = FetchLiveWeather(activeLat, activeLon);
        tickerScrollX = 0.0f;

        char script[320];
        if (!currentWx.isOnline) {
            presenter.OnWeatherChanged(WeatherType::Rainy, true);
            std::snprintf(script, sizeof(script),
                "Oops! There is no active internet connection. Please connect your Wii U to Wi-Fi and press A!");
        } else if (!currentWx.fetchSuccess) {
            presenter.OnWeatherChanged(WeatherType::PartlyCloudy, true);
            std::snprintf(script, sizeof(script),
                "Hmm, I could not reach the weather report for %s right now. Press A to try again!",
                activeName.c_str());
        } else {
            presenter.OnWeatherChanged(WeatherTypeFromWMO(currentWx.wmoCode), currentWx.isDay);
            std::snprintf(script, sizeof(script),
                "Hello! Here is the forecast for %s. It is currently %.0f degrees and %s!",
                activeName.c_str(), currentWx.tempF, currentWx.description.c_str());
        }

        currentScript = script;
        const auto& anchor = anchors[currentAnchorIdx];
        speaker.StartSpeaking(currentScript, anchor.height, anchor.build);
    };

    TriggerForecastUpdate(true);
    VPADStatus vpad{};
    VPADReadError vpadErr;
    Uint64 lastCounter = SDL_GetPerformanceCounter();

    while (WHBProcIsRunning()) {
        Uint64 now = SDL_GetPerformanceCounter();
        float dt = static_cast<float>(now - lastCounter) / static_cast<float>(SDL_GetPerformanceFrequency());
        if (dt > 0.05f) dt = 0.05f;
        lastCounter = now;

        if (VPADRead(VPAD_CHAN_0, &vpad, 1, &vpadErr) > 0 && vpadErr == VPAD_READ_SUCCESS) {
            if (vpad.trigger & VPAD_BUTTON_RIGHT) {
                useCustomLoc = false;
                currentLocIdx = (currentLocIdx + 1) % locations.size();
                TriggerForecastUpdate(false);
            } else if (vpad.trigger & VPAD_BUTTON_LEFT) {
                useCustomLoc = false;
                currentLocIdx = (currentLocIdx == 0) ? (locations.size() - 1) : (currentLocIdx - 1);
                TriggerForecastUpdate(false);
            } else if (vpad.trigger & VPAD_BUTTON_R) {
                useCustomLoc = false;
                currentLocIdx = (currentLocIdx + 10) % locations.size();
                TriggerForecastUpdate(false);
            } else if (vpad.trigger & VPAD_BUTTON_L) {
                useCustomLoc = false;
                currentLocIdx = (currentLocIdx + locations.size() - 10) % locations.size();
                TriggerForecastUpdate(false);
            } else if (vpad.trigger & VPAD_BUTTON_A) {
                TriggerForecastUpdate(true);
            } else if (vpad.trigger & VPAD_BUTTON_X) {
                currentAnchorIdx = (currentAnchorIdx + 1) % anchors.size();
                speaker.StartSpeaking(currentScript, anchors[currentAnchorIdx].height, anchors[currentAnchorIdx].build);
            } else if (vpad.trigger & VPAD_BUTTON_Y) {
                std::string query = OpenWiiUKeyboard(u"Enter City or ZIP / Postal Code");
                if (!query.empty()) {
                    RunLoadingFrames("Searching Location...", 0.45f);
                    std::string foundName;
                    double fLat = 0.0, fLon = 0.0;
                    if (SearchLocationByQuery(query, foundName, fLat, fLon)) {
                        useCustomLoc = true;
                        customLocName = foundName;
                        customLat = fLat;
                        customLon = fLon;
                        TriggerForecastUpdate(false);
                    }
                }
            }
        }

        speaker.Update();
        presenter.isTalking = speaker.IsSpeaking();
        presenter.mouthOpen = speaker.IsMouthOpen();
        presenter.Update(dt);

        // Smooth BGM audio ducking: fades down when Mii speaks, fades back up when done
        if (bgm) {
            float targetVol = presenter.isTalking ? bgmVolDucked : bgmVolNormal;
            float speed = presenter.isTalking ? 180.0f : 90.0f;
            if (currentBgmVol < targetVol) {
                currentBgmVol = std::min(targetVol, currentBgmVol + speed * dt);
            } else if (currentBgmVol > targetVol) {
                currentBgmVol = std::max(targetVol, currentBgmVol - speed * dt);
            }
            Mix_VolumeMusic(static_cast<int>(currentBgmVol));
        }

        // 1. 2.5D Sky / Night Backdrop
        presenter.RenderBackdrop(renderer, 1280, 720);

        // 2. Top Header Frosted Glass Bar
        SDL_Rect topBar = { 32, 18, 1216, 76 };
        NintendoMiiPresenter::DrawFrostedGlassCard(renderer, topBar, { 16, 42, 92, 145 }, true);

        std::string activeName = useCustomLoc ? customLocName : locations[currentLocIdx].name;
        NintendoMiiPresenter::DrawTextSimple(renderer, fontLarge, activeName, 54, 28, { 255, 255, 255, 255 });

        char statusRight[128];
        if (!currentWx.isOnline) {
            std::snprintf(statusRight, sizeof(statusRight), "OFFLINE");
            NintendoMiiPresenter::DrawTextSimple(renderer, fontMedium, statusRight, 1110, 42, { 255, 115, 115, 255 });
        } else if (currentWx.fetchSuccess) {
            std::snprintf(statusRight, sizeof(statusRight), "%.0f F  |  %s",
                currentWx.tempF, currentWx.description.c_str());
            NintendoMiiPresenter::DrawTextSimple(renderer, fontMedium, statusRight, 880, 42, { 185, 232, 255, 255 });
        }

        // 3. 7-Day Forecast Frosted Glass Panel & Cards
        SDL_Rect boardPanel = { 32, 108, 1216, 336 };
        NintendoMiiPresenter::DrawFrostedGlassCard(renderer, boardPanel, { 20, 52, 110, 125 }, true);
        NintendoMiiPresenter::DrawTextSimple(renderer, fontSmall, "7-DAY FORECAST", 54, 120, { 195, 232, 255, 255 });

        int numDays = currentWx.daily.empty() ? 7 : static_cast<int>(currentWx.daily.size());
        int cardW = 156;
        int cardH = 268;
        int gap = 14;
        int startX = 52;
        int cardY = 154;

        for (int i = 0; i < numDays; i++) {
            SDL_Rect cRect = { startX + i * (cardW + gap), cardY, cardW, cardH };
            SDL_Color tint = (i == 0)
                ? SDL_Color{ 48, 132, 224, 175 }
                : SDL_Color{ 26, 76, 152, 145 };
            NintendoMiiPresenter::DrawFrostedGlassCard(renderer, cRect, tint, true);

            int cardCx = cRect.x + cRect.w / 2;
            if (i < static_cast<int>(currentWx.daily.size())) {
                const auto& df = currentWx.daily[i];
                NintendoMiiPresenter::DrawTextSimple(renderer, fontSmall, df.dayName, cardCx, cRect.y + 14, { 255, 255, 255, 255 }, true);
                bool iconDay = (i == 0) ? currentWx.isDay : true;
                NintendoMiiPresenter::DrawWeatherIcon(renderer, df.wmoCode, iconDay, cardCx, cRect.y + 92, 24);

                char tempStr[32];
                std::snprintf(tempStr, sizeof(tempStr), "%d° / %d°", df.highF, df.lowF);
                NintendoMiiPresenter::DrawTextSimple(renderer, fontMedium, tempStr, cardCx, cRect.y + 158, { 255, 255, 255, 255 }, true);
                NintendoMiiPresenter::DrawTextSimple(renderer, fontTiny, ShortWMOLabel(df.wmoCode, iconDay), cardCx, cRect.y + 212, { 195, 230, 255, 255 }, true);
            } else {
                NintendoMiiPresenter::DrawTextSimple(renderer, fontSmall, "---", cardCx, cRect.y + 110, { 210, 225, 245, 255 }, true);
            }
        }

        // 4. Bottom-Left Briefing & Controls Frosted Glass Box (Stopped cleanly before Mii frame)
        SDL_Rect briefingBox = { 32, 462, 954, 228 };
        NintendoMiiPresenter::DrawFrostedGlassCard(renderer, briefingBox, { 18, 46, 98, 145 }, true);
        NintendoMiiPresenter::DrawTextSimple(renderer, fontSmall, "LIVE WEATHER BRIEFING", 56, 478, { 185, 228, 255, 255 });

        // Properly padded clip rect so ticker text never clips on the left edge
        SDL_Rect tickerClip = { 56, 512, briefingBox.w - 48, 44 };
        SDL_RenderSetClipRect(renderer, &tickerClip);
        int textW = 0;
        if (fontMedium && !currentScript.empty()) {
            TTF_SizeUTF8(fontMedium, currentScript.c_str(), &textW, nullptr);
        }
        if (textW > tickerClip.w) {
            tickerScrollX += 58.0f * dt;
            if (tickerScrollX > static_cast<float>(textW + 80)) tickerScrollX = 0.0f;
        } else {
            tickerScrollX = 0.0f;
        }
        NintendoMiiPresenter::DrawTextSimple(renderer, fontMedium, currentScript,
            tickerClip.x - static_cast<int>(tickerScrollX), 518, { 255, 255, 255, 255 });
        SDL_RenderSetClipRect(renderer, nullptr);

        // Sleek Wii U Button Badges with crisp white "A", "X", "Y" letters drawn on top
        auto DrawButtonBadge = [&](int bx, int by, SDL_Color col, const char* letter, const char* label) {
            NintendoMiiPresenter::DrawFilledCircle(renderer, bx, by, 14);
            SDL_SetRenderDrawColor(renderer, col.r, col.g, col.b, 255);
            NintendoMiiPresenter::DrawFilledCircle(renderer, bx, by, 13);
            NintendoMiiPresenter::DrawTextSimple(renderer, fontTiny, letter, bx, by - 9, { 255, 255, 255, 255 }, true);
            NintendoMiiPresenter::DrawTextSimple(renderer, fontSmall, label, bx + 22, by - 11, { 235, 245, 255, 255 });
        };

        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 200);
        DrawButtonBadge(70,  624, { 45, 145, 235, 255 }, "A", "Refresh");
        DrawButtonBadge(235, 624, { 225, 70, 75, 255 },  "X", "Mii");
        DrawButtonBadge(370, 624, { 230, 175, 35, 255 }, "Y", "ZIP");

        // Shifted cleanly left inside briefingBox so it never touches the Mii box border
        NintendoMiiPresenter::DrawTextSimple(renderer, fontTiny,
            "[D-Pad] Location   [L/R] Skip 10   [HOME] Exit", 545, 615, { 185, 215, 245, 255 });

        // 5. Bottom-Right Detailed Nintendo Mii Reporter Box
        SDL_Rect reporterBox = { 1004, 462, 244, 228 };
        presenter.RenderReporterBox(renderer, fontSmall, reporterBox, anchors[currentAnchorIdx]);

        SDL_RenderPresent(renderer);
    }

    speaker.Stop();
    presenter.FreeSprites();
    if (bgm) {
        Mix_HaltMusic();
        Mix_FreeMusic(bgm);
    }
    if (fontLarge)  TTF_CloseFont(fontLarge);
    if (fontMedium) TTF_CloseFont(fontMedium);
    if (fontSmall)  TTF_CloseFont(fontSmall);
    if (fontTiny)   TTF_CloseFont(fontTiny);
    TTF_Quit();
    Mix_CloseAudio();
    Mix_Quit();
    IMG_Quit();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    curl_global_cleanup();
    nn::act::Finalize();
    nn::ac::Finalize();
    WHBUnmountSdCard();
    WHBProcShutdown();
    return 0;
}
