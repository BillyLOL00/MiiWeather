#include <whb/proc.h>
#include <whb/sdcard.h>
#include <nn/act.h>
#include <nn/ac.h>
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
#include "wiiu_input.hpp"

struct LiveWeather {
    bool isOnline = false;
    bool fetchSuccess = false;
    double tempF = 0.0;
    int wmoCode = 0;
    bool isDay = true;
    int utcOffsetSeconds = -21600;
    int localHour = 12;
    int localMinute = 0;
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
}

bool HasActiveInternetConnection() {
    CURL* curl = curl_easy_init();
    if (!curl) return false;

    std::string host = std::string("api.") + "open-meteo.com";
    std::string testUrl = "https://" + host + "/v1/forecast?latitude=30.26&longitude=-97.74&current=temperature_2m";
    curl_easy_setopt(curl, CURLOPT_URL, testUrl.c_str());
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

    std::string host = std::string("api.") + "open-meteo.com";
    char queryBuf[384];
    std::snprintf(queryBuf, sizeof(queryBuf),
        "/v1/forecast?latitude=%.4f&longitude=%.4f"
        "&current=temperature_2m,weather_code,is_day"
        "&daily=weather_code,temperature_2m_max,temperature_2m_min"
        "&temperature_unit=fahrenheit&timezone=auto",
        lat, lon);
    std::string fullUrl = "https://" + host + queryBuf;

    std::string response;
    curl_easy_setopt(curl, CURLOPT_URL, fullUrl.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteStringCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 4L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 6L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

    if (curl_easy_perform(curl) == CURLE_OK && !response.empty()) {
        size_t offPos = response.find("\"utc_offset_seconds\":");
        if (offPos != std::string::npos) {
            result.utcOffsetSeconds = std::atoi(response.c_str() + offPos + 21);
        }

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
            if (!result.daily.empty() && result.fetchSuccess) {
                int curRounded = static_cast<int>(std::round(result.tempF));
                if (curRounded > result.daily[0].highF) result.daily[0].highF = curRounded;
                if (curRounded < result.daily[0].lowF)  result.daily[0].lowF  = curRounded;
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
    size_t first = query.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return false;
    size_t last = query.find_last_not_of(" \t\r\n");
    std::string cleanQuery = query.substr(first, last - first + 1);
    if (cleanQuery.size() < 2) return false;

    bool isNumericQuery = true;
    for (char ch : cleanQuery) {
        if (!std::isdigit(static_cast<unsigned char>(ch)) && ch != '-' && ch != ' ') {
            isNumericQuery = false;
            break;
        }
    }

    CURL* curl = curl_easy_init();
    if (!curl) return false;

    char* escaped = curl_easy_escape(curl, cleanQuery.c_str(), static_cast<int>(cleanQuery.size()));
    std::string geoHost = std::string("geocoding-api.") + "open-meteo.com";
    std::string fullUrl = "https://" + geoHost + "/v1/search?name="
                        + (escaped ? escaped : "") + "&count=5&language=en&format=json";
    if (escaped) curl_free(escaped);

    std::string response;
    curl_easy_setopt(curl, CURLOPT_URL, fullUrl.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteStringCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 4L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 6L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

    bool ok = false;
    if (curl_easy_perform(curl) == CURLE_OK && !response.empty()) {
        size_t resPos = response.find("\"results\":[{");
        if (resPos != std::string::npos) {
            size_t searchPos = resPos;
            while (true) {
                size_t nPos = response.find("\"name\":\"", searchPos);
                if (nPos == std::string::npos) break;
                size_t nextObj = response.find("},{", nPos);
                size_t blockEnd = (nextObj != std::string::npos) ? nextObj : response.size();

                size_t nEnd = response.find('"', nPos + 8);
                std::string city = (nEnd != std::string::npos) ? response.substr(nPos + 8, nEnd - (nPos + 8)) : "";

                long population = 0;
                size_t popPos = response.find("\"population\":", nPos);
                if (popPos != std::string::npos && popPos < blockEnd) {
                    population = std::atol(response.c_str() + popPos + 13);
                }

                bool validMatch = isNumericQuery || (population >= 500);

                size_t latPos = response.find("\"latitude\":", nPos);
                size_t lonPos = response.find("\"longitude\":", nPos);
                if (validMatch && !city.empty() && latPos != std::string::npos && lonPos != std::string::npos) {
                    std::string admin;
                    size_t aPos = response.find("\"admin1\":\"", nPos);
                    if (aPos != std::string::npos && aPos < blockEnd) {
                        size_t aEnd = response.find('"', aPos + 10);
                        if (aEnd != std::string::npos) admin = response.substr(aPos + 10, aEnd - (aPos + 10));
                    }
                    outName = admin.empty() ? city : (city + ", " + admin);
                    outLat = std::atof(response.c_str() + latPos + 11);
                    outLon = std::atof(response.c_str() + lonPos + 12);
                    ok = true;
                    break;
                }

                if (nextObj == std::string::npos) break;
                searchPos = nextObj + 3;
            }
        }
    }
    curl_easy_cleanup(curl);
    return ok;
}

int main(int argc, char** argv) {
    WHBProcInit();
    WHBMountSdCard();
    nn::ac::Initialize();
    nn::act::Initialize();
    InitAllWiiUControllers();
    curl_global_init(CURL_GLOBAL_DEFAULT);
    std::srand(static_cast<unsigned int>(OSGetSystemTime() & 0xFFFFFFFF));

    nn::act::SlotNo slot = nn::act::GetSlotNo();
    int16_t rawUserName[nn::act::MiiNameSize]{};
    std::string loggedInUserName = "Friend";
    if (nn::act::GetMiiNameEx(rawUserName, slot).IsSuccess()) {
        std::string parsed;
        for (size_t i = 0; i < nn::act::MiiNameSize && rawUserName[i] != 0; i++) {
            if (rawUserName[i] > 0 && rawUserName[i] < 0x80) {
                parsed.push_back(static_cast<char>(rawUserName[i]));
            }
        }
        if (!parsed.empty()) loggedInUserName = parsed;
    }

    nn::act::SimpleAddressId addrId = 0;
    uint16_t countryId = 49;
    uint16_t stateId   = 48;
    if (nn::act::GetSimpleAddressId(&addrId, slot).IsSuccess() && addrId != 0) {
        countryId = (addrId >> 16) & 0xFFFF;
        stateId   = addrId & 0xFFFF;
    }

    const auto& locations = GetWeatherLocations();
    size_t currentLocIdx = FindLocationIndexByNNID(countryId, stateId);
    bool useCustomLoc = false;
    std::string customLocName = locations[currentLocIdx].name;
    double customLat = locations[currentLocIdx].lat;
    double customLon = locations[currentLocIdx].lon;

    SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO);
    IMG_Init(IMG_INIT_PNG);
    Mix_Init(MIX_INIT_MP3);
    TTF_Init();

    // Independent TV Window (1280x720) and GamePad DRC Window (854x480)
    SDL_Window* tvWindow = SDL_CreateWindow("MiiWeather TV",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 720, 0);
    SDL_Renderer* tvRenderer = SDL_CreateRenderer(tvWindow, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    SDL_RenderSetLogicalSize(tvRenderer, 1280, 720);

    SDL_Window* drcWindow = SDL_CreateWindow("MiiWeather DRC",
        SDL_WINDOWPOS_CENTERED_DISPLAY(1), SDL_WINDOWPOS_CENTERED_DISPLAY(1), 854, 480, 0);
    SDL_Renderer* drcRenderer = drcWindow
        ? SDL_CreateRenderer(drcWindow, -1, SDL_RENDERER_ACCELERATED)
        : nullptr;
    if (drcRenderer) {
        SDL_RenderSetLogicalSize(drcRenderer, 1280, 720);
    }

    }

    Mix_OpenAudio(48000, AUDIO_S16SYS, 2, 2048);

    auto loadBgmTrack = [](const char* filename) -> Mix_Music* {
        char path[128];
        std::snprintf(path, sizeof(path), "fs:/vol/content/audio/%s", filename);
        Mix_Music* m = Mix_LoadMUS(path);
        if (!m) {
            std::snprintf(path, sizeof(path), "assets/audio/%s", filename);
            m = Mix_LoadMUS(path);
        }
        if (!m) {
            std::snprintf(path, sizeof(path), "Assets/audio/%s", filename);
            m = Mix_LoadMUS(path);
        }
        return m;
    };

    Mix_Music* bgmDay    = loadBgmTrack("bgm.mp3");
    Mix_Music* bgmSunset = loadBgmTrack("bgm2.mp3");
    Mix_Music* bgmNight  = loadBgmTrack("bgm3.mp3");
    if (!bgmSunset) bgmSunset = bgmDay;
    if (!bgmNight)  bgmNight  = bgmDay;

    Mix_Music* activeBgm  = nullptr;
    Mix_Music* pendingBgm = nullptr;
    float currentBgmVol   = 0.0f;
    const float bgmVolNormal = 88.0f;
    const float bgmVolDucked = 22.0f;

    auto GetBgmForHour = [&](int hour24) -> Mix_Music* {
        if (hour24 >= 20 || hour24 < 5) return bgmNight;
        if (hour24 >= 17 && hour24 < 20) return bgmSunset;
        return bgmDay;
    };

    void* fontData = nullptr;
    uint32_t fontSize = 0;
    TTF_Font* fontLarge  = nullptr;
    TTF_Font* fontMedium = nullptr;
    TTF_Font* fontSmall  = nullptr;
    TTF_Font* fontTiny   = nullptr;
    if (OSGetSharedData(OS_SHAREDDATATYPE_FONT_STANDARD, 0, &fontData, &fontSize) && fontData) {
        fontLarge  = TTF_OpenFontRW(SDL_RWFromConstMem(fontData, fontSize), 1, 30);
        fontMedium = TTF_OpenFontRW(SDL_RWFromConstMem(fontData, fontSize), 1, 21);
        fontSmall  = TTF_OpenFontRW(SDL_RWFromConstMem(fontData, fontSize), 1, 16);
        fontTiny   = TTF_OpenFontRW(SDL_RWFromConstMem(fontData, fontSize), 1, 14);
    }

    MiiAnchorProfile mainAnchor = { "Weatherman", "anchor", 68, 64 };

    NintendoMiiPresenter presenter;
    MiiGibberishSpeaker speaker;
    LiveWeather currentWx;
    std::string currentScript;
    float tickerScrollX = 0.0f;
    float zipErrorBannerTimer = 0.0f;

    bool hasHomeOffset = false;
    int homeUtcOffsetSec = -21600;

    auto UpdateLiveCityClock = [&]() {
        if (!hasHomeOffset && currentWx.fetchSuccess && !useCustomLoc) {
            homeUtcOffsetSec = currentWx.utcOffsetSeconds;
            hasHomeOffset = true;
        }
        int64_t localSecs2000 = OSTicksToSeconds(OSGetTime());
        int64_t utcSecs2000   = localSecs2000 - static_cast<int64_t>(homeUtcOffsetSec);
        int64_t citySecs2000  = utcSecs2000 + static_cast<int64_t>(currentWx.utcOffsetSeconds);
        OSCalendarTime cal{};
        OSTicksToCalendarTime(OSSecondsToTicks(citySecs2000), &cal);
        currentWx.localHour = cal.tm_hour;
        currentWx.localMinute = cal.tm_min;
        presenter.localHour = currentWx.localHour;
    };

    auto BuildGreetingBanner = [&](int hour24, int minute) -> std::string {
        int hour12 = hour24 % 12;
        if (hour12 == 0) hour12 = 12;
        const char* ampm = (hour24 >= 12) ? "PM" : "AM";

        const char* greeting = "Good afternoon";
        if (hour24 >= 0 && hour24 < 5)        greeting = "Ya Early Bird";
        else if (hour24 >= 5 && hour24 < 12)  greeting = "Good morning";
        else if (hour24 >= 12 && hour24 < 17) greeting = "Good afternoon";
        else if (hour24 >= 17 && hour24 < 20) greeting = "Good evening";
        else                                  greeting = "Goodnight";

        char buf[128];
        std::snprintf(buf, sizeof(buf), "%d:%02d %s  |  %s, %s!",
            hour12, minute, ampm, greeting, loggedInUserName.c_str());
        return std::string(buf);
    };

    auto RunLoadingFrames = [&](const std::string& msg, float minSeconds) {
        float elapsed = 0.0f;
        Uint64 prev = SDL_GetPerformanceCounter();
        while (WHBProcIsRunning() && elapsed < minSeconds) {
            Uint64 now = SDL_GetPerformanceCounter();
            float dt = static_cast<float>(now - prev) / static_cast<float>(SDL_GetPerformanceFrequency());
            prev = now;
            elapsed += dt;
            presenter.RenderLoadingScreen(tvRenderer, fontMedium, fontSmall, 1280, 720, elapsed, msg);
            SDL_RenderPresent(tvRenderer);
            if (drcRenderer) {
                presenter.RenderLoadingScreen(drcRenderer, fontMedium, fontSmall, 1280, 720, elapsed, msg);
                SDL_RenderPresent(drcRenderer);
            }
        }
    };

    auto TriggerForecastUpdate = [&](bool showLoader = true) {
        std::string activeName = useCustomLoc ? customLocName : locations[currentLocIdx].name;
        double activeLat = useCustomLoc ? customLat : locations[currentLocIdx].lat;
        double activeLon = useCustomLoc ? customLon : locations[currentLocIdx].lon;

        if (showLoader) {
            float randomLoadSecs = 1.0f + static_cast<float>(std::rand() % 901) / 100.0f;
            RunLoadingFrames("Welcome, " + loggedInUserName, randomLoadSecs);
        }

        currentWx = FetchLiveWeather(activeLat, activeLon);
        UpdateLiveCityClock();
        tickerScrollX = 0.0f;

        char script[320];
        if (!currentWx.isOnline) {
            presenter.OnWeatherChanged(WeatherType::Rainy, true, currentWx.localHour, 70.0);
            std::snprintf(script, sizeof(script),
                "Oops! There is no active internet connection. Please connect your Wii U to Wi-Fi and press A!");
        } else if (!currentWx.fetchSuccess) {
            presenter.OnWeatherChanged(WeatherType::PartlyCloudy, true, currentWx.localHour, 70.0);
            std::snprintf(script, sizeof(script),
                "Hmm, I could not reach the weather report for %s right now. Press A to try again!",
                activeName.c_str());
        } else {
            presenter.OnWeatherChanged(WeatherTypeFromWMO(currentWx.wmoCode), currentWx.isDay, currentWx.localHour, currentWx.tempF);
            std::snprintf(script, sizeof(script),
                "Hello %s! Here is the forecast for %s. It is currently %.0f degrees and %s!",
                loggedInUserName.c_str(), activeName.c_str(), currentWx.tempF, currentWx.description.c_str());
        }

        currentScript = script;
        speaker.StartSpeaking(currentScript, mainAnchor.height, mainAnchor.build);
    };

    TriggerForecastUpdate(true);

    auto RenderForecastScene = [&](SDL_Renderer* r, bool wiimoteMode, bool showIRCursor, int irX, int irY, float dt) {
        if (!r) return;

        // 1. Dynamic Time-of-Day Sky
        presenter.RenderBackdrop(r, 1280, 720);

        // 2. Top See-Through Blue-Tinted Glass Bar
        SDL_Rect topBar = { 32, 16, 1216, 80 };
        NintendoMiiPresenter::DrawFrostedGlassCard(r, topBar, { 24, 78, 165, 86 }, true, 20);

        std::string activeName = useCustomLoc ? customLocName : locations[currentLocIdx].name;
        NintendoMiiPresenter::DrawTextSimple(r, fontLarge, activeName, 54, 24, { 255, 255, 255, 255 });

        std::string greetingLine = BuildGreetingBanner(currentWx.localHour, currentWx.localMinute);
        NintendoMiiPresenter::DrawTextSimple(r, fontSmall, greetingLine, 56, 62, { 210, 240, 255, 255 });

        char statusRight[128];
        if (!currentWx.isOnline) {
            NintendoMiiPresenter::DrawTextSimple(r, fontMedium, "OFFLINE", 1115, 42, { 255, 115, 115, 255 });
        } else if (currentWx.fetchSuccess) {
            std::snprintf(statusRight, sizeof(statusRight), "Now: %.0f F  |  %s",
                currentWx.tempF, currentWx.description.c_str());
            NintendoMiiPresenter::DrawTextSimple(r, fontMedium, statusRight, 900, 42, { 255, 255, 255, 255 });
        }

        // 3. See-Through Blue-Tinted Glass 7-Day Forecast Board
        SDL_Rect boardPanel = { 32, 110, 1216, 334 };
        NintendoMiiPresenter::DrawFrostedGlassCard(r, boardPanel, { 28, 86, 175, 76 }, true, 20);
        NintendoMiiPresenter::DrawTextSimple(r, fontSmall, "7-DAY FORECAST  (HIGH / LOW)", 54, 122, { 215, 242, 255, 255 });

        int numDays = currentWx.daily.empty() ? 7 : static_cast<int>(currentWx.daily.size());
        int cardW = 156, cardH = 266, gap = 14, startX = 52, cardY = 154;

        for (int i = 0; i < numDays; i++) {
            SDL_Rect cRect = { startX + i * (cardW + gap), cardY, cardW, cardH };
            SDL_Color tint = (i == 0)
                ? SDL_Color{ 52, 145, 235, 108 }
                : SDL_Color{ 30, 96, 188, 82 };
            NintendoMiiPresenter::DrawFrostedGlassCard(r, cRect, tint, true, 16);

            int cardCx = cRect.x + cRect.w / 2;
            if (i < static_cast<int>(currentWx.daily.size())) {
                const auto& df = currentWx.daily[i];
                NintendoMiiPresenter::DrawTextSimple(r, fontSmall, df.dayName, cardCx, cRect.y + 14, { 255, 255, 255, 255 }, true);
                bool iconDay = (i == 0) ? currentWx.isDay : true;
                NintendoMiiPresenter::DrawWeatherIcon(r, df.wmoCode, iconDay, cardCx, cRect.y + 92, 24);

                char tempStr[32];
                std::snprintf(tempStr, sizeof(tempStr), "%d / %d F", df.highF, df.lowF);
                NintendoMiiPresenter::DrawTextSimple(r, fontMedium, tempStr, cardCx, cRect.y + 158, { 255, 255, 255, 255 }, true);
                NintendoMiiPresenter::DrawTextSimple(r, fontTiny, ShortWMOLabel(df.wmoCode, iconDay), cardCx, cRect.y + 212, { 210, 238, 255, 255 }, true);
            } else {
                NintendoMiiPresenter::DrawTextSimple(r, fontSmall, "---", cardCx, cRect.y + 110, { 220, 235, 255, 255 }, true);
            }
        }

        // 4. Bottom-Left See-Through Blue Glass Briefing Box
        SDL_Rect briefingBox = { 32, 460, 954, 230 };
        NintendoMiiPresenter::DrawFrostedGlassCard(r, briefingBox, { 24, 80, 168, 86 }, true, 20);
        NintendoMiiPresenter::DrawTextSimple(r, fontSmall, "LIVE WEATHER BRIEFING", 56, 476, { 210, 240, 255, 255 });

        SDL_Rect tickerClip = { 56, 510, briefingBox.w - 48, 44 };
        SDL_RenderSetClipRect(r, &tickerClip);
        NintendoMiiPresenter::DrawTextSimple(r, fontMedium, currentScript,
            tickerClip.x - static_cast<int>(tickerScrollX), 516, { 255, 255, 255, 255 });
        SDL_RenderSetClipRect(r, nullptr);

        auto DrawButtonBadge = [&](int bx, int by, SDL_Color col, const char* letter, const char* label) {
            SDL_SetRenderDrawColor(r, 255, 255, 255, 210);
            NintendoMiiPresenter::DrawFilledCircle(r, bx, by, 14);
            SDL_SetRenderDrawColor(r, col.r, col.g, col.b, 255);
            NintendoMiiPresenter::DrawFilledCircle(r, bx, by, 13);
            NintendoMiiPresenter::DrawTextSimple(r, fontTiny, letter, bx, by - 9, { 255, 255, 255, 255 }, true);
            NintendoMiiPresenter::DrawTextSimple(r, fontSmall, label, bx + 22, by - 11, { 240, 248, 255, 255 });
        };

        if (wiimoteMode) {
            // TV Wii Remote Prompt Layout: (A) Refresh  (1) ZIP  [-/+] Skip 10
            DrawButtonBadge(70,  624, { 45, 165, 245, 255 }, "A", "Refresh");
            DrawButtonBadge(235, 624, { 52, 185, 115, 255 }, "1", "ZIP");
            NintendoMiiPresenter::DrawTextSimple(r, fontTiny,
                "[+] D-Pad Location   [-/+] Skip 10   [HOME] Exit", 465, 615, { 205, 232, 255, 255 });
        } else {
            // GamePad / Pro Controller Layout: (A) Refresh  (Y) ZIP  [L/R] Skip 10
            DrawButtonBadge(70,  624, { 45, 145, 235, 255 }, "A", "Refresh");
            DrawButtonBadge(235, 624, { 230, 175, 35, 255 }, "Y", "ZIP");
            NintendoMiiPresenter::DrawTextSimple(r, fontTiny,
                "[D-Pad] Location   [L/R] Skip 10   [HOME] Exit", 475, 615, { 205, 232, 255, 255 });
        }

        if (zipErrorBannerTimer > 0.0f) {
            Uint8 alpha = (zipErrorBannerTimer < 0.5f)
                ? static_cast<Uint8>((zipErrorBannerTimer / 0.5f) * 210.0f)
                : 210;
            SDL_Rect errPill = { 56, 562, 430, 34 };
            NintendoMiiPresenter::DrawRoundedFill(r, errPill, 14, { 165, 34, 48, alpha });
            NintendoMiiPresenter::DrawRoundedOutline(r, errPill, 14, { 255, 165, 175, alpha });
            SDL_SetRenderDrawColor(r, 255, 110, 120, alpha);
            NintendoMiiPresenter::DrawFilledCircle(r, errPill.x + 18, errPill.y + 17, 5);
            NintendoMiiPresenter::DrawTextSimple(r, fontSmall,
                "Sorry, No Such ZIP Or Place Exists!", errPill.x + 32, errPill.y + 6, { 255, 245, 245, alpha });
        }

        // 5. Bottom-Right Mii Weatherman Box
        SDL_Rect reporterBox = { 1004, 460, 244, 230 };
        presenter.RenderReporterBox(r, fontSmall, reporterBox, mainAnchor);

        // 6. Live Wii Remote IR Pointer Cursor on TV when pointing at the screen
        if (wiimoteMode && showIRCursor) {
            SDL_SetRenderDrawColor(r, 40, 195, 255, 230);
            NintendoMiiPresenter::DrawFilledCircle(r, irX, irY, 10);
            SDL_SetRenderDrawColor(r, 255, 255, 255, 255);
            NintendoMiiPresenter::DrawFilledCircle(r, irX, irY, 6);
        }

        SDL_RenderPresent(r);
    };
    Uint64 lastCounter = SDL_GetPerformanceCounter();
    while (WHBProcIsRunning()) {
        Uint64 now = SDL_GetPerformanceCounter();
        float dt = static_cast<float>(now - lastCounter) / static_cast<float>(SDL_GetPerformanceFrequency());
        if (dt > 0.05f) dt = 0.05f;
        lastCounter = now;

        UpdateLiveCityClock();
        UpdateControllerRumble(dt);
        if (zipErrorBannerTimer > 0.0f) {
            zipErrorBannerTimer = std::max(0.0f, zipErrorBannerTimer - dt);
        }

        UnifiedInput input = PollAllControllers();
        if (input.right) {
            useCustomLoc = false;
            currentLocIdx = (currentLocIdx + 1) % locations.size();
            TriggerForecastUpdate(false);
        } else if (input.left) {
            useCustomLoc = false;
            currentLocIdx = (currentLocIdx == 0) ? (locations.size() - 1) : (currentLocIdx - 1);
            TriggerForecastUpdate(false);
        } else if (input.btnR) {
            useCustomLoc = false;
            currentLocIdx = (currentLocIdx + 10) % locations.size();
            TriggerForecastUpdate(false);
        } else if (input.btnL) {
            useCustomLoc = false;
            currentLocIdx = (currentLocIdx + locations.size() - 10) % locations.size();
            TriggerForecastUpdate(false);
        } else if (input.btnA || (input.hasTouch && input.touchX >= 45 && input.touchX <= 200 && input.touchY >= 600 && input.touchY <= 650)) {
            TriggerForecastUpdate(true);
        } else if (input.btnY || (input.hasTouch && input.touchX >= 210 && input.touchX <= 340 && input.touchY >= 600 && input.touchY <= 650)) {
            std::string query = ShowSleekGlassKeyboard(tvRenderer, drcRenderer, fontLarge, fontMedium, fontSmall,
                "Enter City Name or ZIP / Postal Code");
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
                } else {
                    zipErrorBannerTimer = 3.6f;
                    TriggerFullControllerRumble(0.45f);
                }
            }
        }

        speaker.Update();
        presenter.isTalking = speaker.IsSpeaking();
        presenter.mouthOpen = speaker.IsMouthOpen();
        presenter.Update(dt);

        // Update ticker scroll position once per frame before rendering both screens
        int textW = 0;
        if (fontMedium && !currentScript.empty()) {
            TTF_SizeUTF8(fontMedium, currentScript.c_str(), &textW, nullptr);
        }
        if (textW > 906) {
            tickerScrollX += 58.0f * dt;
            if (tickerScrollX > static_cast<float>(textW + 80)) tickerScrollX = 0.0f;
        } else {
            tickerScrollX = 0.0f;
        }

        // Smooth Time-of-Day Music Crossfade (Day: bgm.mp3 | Sunset: bgm2.mp3 | Night: bgm3.mp3)
        Mix_Music* desiredBgm = GetBgmForHour(currentWx.localHour);
        if (desiredBgm != nullptr && desiredBgm != activeBgm && pendingBgm != desiredBgm) {
            pendingBgm = desiredBgm;
            if (!activeBgm) {
                activeBgm = pendingBgm;
                pendingBgm = nullptr;
                currentBgmVol = 0.0f;
                Mix_VolumeMusic(0);
                Mix_FadeInMusic(activeBgm, -1, 1100);
            }
        }

        if (activeBgm) {
            if (pendingBgm != nullptr) {
                currentBgmVol = std::max(0.0f, currentBgmVol - 95.0f * dt);
                Mix_VolumeMusic(static_cast<int>(currentBgmVol));
                if (currentBgmVol <= 0.5f) {
                    Mix_HaltMusic();
                    activeBgm = pendingBgm;
                    pendingBgm = nullptr;
                    currentBgmVol = 0.0f;
                    Mix_VolumeMusic(0);
                    Mix_FadeInMusic(activeBgm, -1, 1100);
                }
            } else {
                float targetVol = presenter.isTalking ? bgmVolDucked : bgmVolNormal;
                float speed = presenter.isTalking ? 180.0f : 75.0f;
                if (currentBgmVol < targetVol) currentBgmVol = std::min(targetVol, currentBgmVol + speed * dt);
                else if (currentBgmVol > targetVol) currentBgmVol = std::max(targetVol, currentBgmVol - speed * dt);
                Mix_VolumeMusic(static_cast<int>(currentBgmVol));
            }
        }

        // Render TV (switches to Wii Remote controls when a Wii Remote is detected) & GamePad (always keeps GamePad/touch layout)
        RenderForecastScene(tvRenderer, input.hasActiveWiimote, input.hasIR, input.irX, input.irY, dt);
        RenderForecastScene(drcRenderer, false, false, 0, 0, dt);
    }

    speaker.Stop();
    presenter.FreeSprites();
    Mix_HaltMusic();
    if (bgmNight && bgmNight != bgmDay)   Mix_FreeMusic(bgmNight);
    if (bgmSunset && bgmSunset != bgmDay) Mix_FreeMusic(bgmSunset);
    if (bgmDay)                           Mix_FreeMusic(bgmDay);
    if (fontLarge)  TTF_CloseFont(fontLarge);
    if (fontMedium) TTF_CloseFont(fontMedium);
    if (fontSmall)  TTF_CloseFont(fontSmall);
    if (fontTiny)   TTF_CloseFont(fontTiny);
    TTF_Quit();
    Mix_CloseAudio();
    Mix_Quit();
    IMG_Quit();
    if (drcRenderer) SDL_DestroyRenderer(drcRenderer);
    if (drcWindow)   SDL_DestroyWindow(drcWindow);
    SDL_DestroyRenderer(tvRenderer);
    SDL_DestroyWindow(tvWindow);
    SDL_Quit();
    curl_global_cleanup();
    ShutdownAllWiiUControllers();
    nn::act::Finalize();
    nn::ac::Finalize();
    WHBUnmountSdCard();
    WHBProcShutdown();
    return 0;
}
