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

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <vector>

#include "locations.hpp"
#include "MiiVoice.hpp"
#include "nintendo_mii_presenter.hpp"
#include "trusted_roots.hpp"

struct LiveWeather {
    bool networkConnected = false;
    bool fetchSuccess = false;
    double tempF = 0.0;
    int wmoCode = 0;
    const char* description = "Unavailable";
    std::string statusText = "Weather data unavailable";
    size_t dayCount = 0;
    std::array<int, 7> dailyCode = {};
    std::array<double, 7> dailyHighF = {};
    std::array<double, 7> dailyLowF = {};
    std::array<std::string, 7> dailyDate = {};
};

struct LoadingContext {
    SDL_Renderer* renderer = nullptr;
    TTF_Font* font = nullptr;
    Uint64 startCounter = 0;
};

struct AccountMiiProfile {
    nn::act::SlotNo slot = 0;
    FFLiMiiDataCore core = {};
    std::string name = "Mii";
    std::string id;
    uint8_t height = 64;
    uint8_t build = 64;
    uint16_t countryId = 49;
    uint16_t stateId = 48;
};

struct SavedMiiLocation {
    bool canada = false;
    std::string postalCode;
    std::string name;
    double latitude = 0.0;
    double longitude = 0.0;
};

enum class SavedLocationLoadResult {
    Missing,
    Loaded,
    Invalid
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

static int LoadingProgressCallback(void* context, curl_off_t downloadTotal,
                                   curl_off_t downloadNow, curl_off_t uploadTotal,
                                   curl_off_t uploadNow);

static bool JsonNumberArray(const std::string& json, const char* key,
                            double* values, size_t capacity, size_t* count) {
    if (!values || !count) return false;
    const std::string token = std::string("\"") + key + "\"";
    size_t pos = json.find(token);
    if (pos == std::string::npos) return false;
    pos = json.find('[', pos + token.size());
    if (pos == std::string::npos) return false;
    ++pos;

    size_t parsed = 0;
    while (pos < json.size()) {
        while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\n' ||
               json[pos] == '\r' || json[pos] == '\t' || json[pos] == ',')) {
            ++pos;
        }
        if (pos == json.size() || json[pos] == ']') break;
        if (parsed == capacity) return false;
        char* end = nullptr;
        const double value = std::strtod(json.c_str() + pos, &end);
        if (end == json.c_str() + pos) return false;
        values[parsed++] = value;
        pos = static_cast<size_t>(end - json.c_str());
    }
    *count = parsed;
    return parsed > 0;
}

static bool JsonStringArray(const std::string& json, const char* key,
                            std::string* values, size_t capacity, size_t* count) {
    if (!values || !count) return false;
    const std::string token = std::string("\"") + key + "\"";
    size_t pos = json.find(token);
    if (pos == std::string::npos) return false;
    pos = json.find('[', pos + token.size());
    if (pos == std::string::npos) return false;
    ++pos;

    size_t parsed = 0;
    while (pos < json.size()) {
        while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\n' ||
               json[pos] == '\r' || json[pos] == '\t' || json[pos] == ',')) {
            ++pos;
        }
        if (pos == json.size() || json[pos] == ']') break;
        if (json[pos] != '"' || parsed == capacity) return false;
        const size_t end = json.find('"', pos + 1);
        if (end == std::string::npos) return false;
        values[parsed++] = json.substr(pos + 1, end - pos - 1);
        pos = end + 1;
    }
    *count = parsed;
    return parsed > 0;
}

static std::string MiiIdToHex(const FFLiMiiDataCore& mii, nn::act::SlotNo slot) {
    const uint8_t* bytes = reinterpret_cast<const uint8_t*>(&mii.mii_id);
    bool hasId = false;
    char hex[sizeof(mii.mii_id) * 2 + 1] = {};
    for (size_t i = 0; i < sizeof(mii.mii_id); ++i) {
        hasId = hasId || bytes[i] != 0;
        std::snprintf(hex + i * 2, 3, "%02X", bytes[i]);
    }
    if (hasId) return hex;

    char fallback[16];
    std::snprintf(fallback, sizeof(fallback), "slot-%02u", static_cast<unsigned>(slot));
    return fallback;
}

static std::string MiiNameToUtf8(const int16_t* name, size_t length);

static bool ReadAccountMiiProfile(nn::act::SlotNo slot, AccountMiiProfile* profile,
                                  bool requireOccupied = true) {
    if (!profile || (requireOccupied && !nn::act::IsSlotOccupied(slot))) return false;

    FFLStoreData storeData = {};
    if (!nn::act::GetMiiEx(&storeData, slot).IsSuccess()) return false;

    AccountMiiProfile result;
    result.slot = slot;
    result.core = storeData.data.core;
    result.height = result.core.size;
    result.build = result.core.fatness;
    result.id = MiiIdToHex(result.core, slot);

    int16_t nameUtf16[nn::act::MiiNameSize] = {};
    if (nn::act::GetMiiNameEx(nameUtf16, slot).IsSuccess()) {
        const std::string name = MiiNameToUtf8(nameUtf16, nn::act::MiiNameSize);
        if (!name.empty()) result.name = name;
    }

    nn::act::SimpleAddressId addressId = 0;
    if (nn::act::GetSimpleAddressId(&addressId, slot).IsSuccess() && addressId != 0) {
        result.countryId = (addressId >> 16) & 0xFFFF;
        result.stateId = addressId & 0xFFFF;
    }
    *profile = result;
    return true;
}

static std::vector<AccountMiiProfile> GetAccountMiiProfiles() {
    std::vector<AccountMiiProfile> profiles;
    constexpr nn::act::SlotNo kAccountSlotCount = 12;
    for (nn::act::SlotNo slot = 0; slot < kAccountSlotCount; ++slot) {
        AccountMiiProfile profile;
        if (ReadAccountMiiProfile(slot, &profile)) {
            profiles.push_back(profile);
        }
    }
    return profiles;
}

static std::string GetProfileDirectory(const std::string& sdRoot) {
    if (sdRoot.empty()) return {};
    std::string root = sdRoot;
    while (root.size() > 1 && root.back() == '/') root.pop_back();
    return root + "/wiiu/apps/MiiWeather";
}

static std::string GetProfileSettingsPath(const AccountMiiProfile& profile,
                                          const std::string& sdRoot) {
    const std::string directory = GetProfileDirectory(sdRoot);
    if (directory.empty()) return {};
    return directory + "/profile_" + profile.id + ".txt";
}

static bool EnsureProfileDirectory(const std::string& sdRoot) {
    if (sdRoot.empty()) return false;
    std::string root = sdRoot;
    while (root.size() > 1 && root.back() == '/') root.pop_back();

    const std::string paths[] = {
        root + "/wiiu",
        root + "/wiiu/apps",
        root + "/wiiu/apps/MiiWeather"
    };
    for (const std::string& path : paths) {
        struct stat info = {};
        if (stat(path.c_str(), &info) == 0) {
            if (!S_ISDIR(info.st_mode)) return false;
            continue;
        }
        if (errno != ENOENT && errno != 0) return false;
        if (mkdir(path.c_str(), 0777) != 0) {
            if (errno != EEXIST || stat(path.c_str(), &info) != 0 || !S_ISDIR(info.st_mode)) {
                return false;
            }
        }
    }
    return true;
}

static bool IsValidPostalCode(const std::string& postalCode, bool canada) {
    if (postalCode.size() != (canada ? 6u : 5u)) return false;
    for (size_t i = 0; i < postalCode.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(postalCode[i]);
        const bool valid = canada
            ? (i % 2 == 0
                ? std::strchr("ABCEGHJKLMNPRSTVXY", c) != nullptr
                : (c >= '0' && c <= '9'))
            : (c >= '0' && c <= '9');
        if (!valid) return false;
    }
    return true;
}

static VoiceMood VoiceMoodFromWmo(int code) {
    if (code <= 2) return VoiceMood::Happy;
    if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82) || code >= 95) {
        return VoiceMood::Worried;
    }
    return VoiceMood::Neutral;
}

static bool ReadConfigLine(FILE* file, std::string* value) {
    if (!file || !value) return false;
    char line[160];
    if (!std::fgets(line, sizeof(line), file)) return false;
    const size_t length = std::strlen(line);
    if (length == 0 || (line[length - 1] != '\n' && !std::feof(file))) return false;
    size_t end = length;
    while (end > 0 && (line[end - 1] == '\n' || line[end - 1] == '\r')) --end;
    value->assign(line, end);
    return true;
}

static bool ParseCoordinate(const std::string& text, double* coordinate,
                            double minimum, double maximum) {
    if (!coordinate || text.empty()) return false;
    char* end = nullptr;
    const double value = std::strtod(text.c_str(), &end);
    if (end == text.c_str() || *end != '\0' ||
        !(value >= minimum && value <= maximum)) {
        return false;
    }
    *coordinate = value;
    return true;
}

static SavedLocationLoadResult LoadSavedMiiLocation(
    const AccountMiiProfile& profile, const std::string& sdRoot, bool expectedCanada,
    SavedMiiLocation* saved) {
    if (!saved) return SavedLocationLoadResult::Invalid;
    if (sdRoot.empty()) return SavedLocationLoadResult::Missing;
    const std::string path = GetProfileSettingsPath(profile, sdRoot);
    if (path.empty()) return SavedLocationLoadResult::Invalid;

    FILE* file = std::fopen(path.c_str(), "r");
    if (!file && errno == ENOENT) {
        file = std::fopen((path + ".bak").c_str(), "r");
    }
    if (!file) return errno == ENOENT ? SavedLocationLoadResult::Missing
                                     : SavedLocationLoadResult::Invalid;

    std::string version, country, postalCode, latitude, longitude, name;
    const bool readSuccess = ReadConfigLine(file, &version) &&
        ReadConfigLine(file, &country) &&
        ReadConfigLine(file, &postalCode) &&
        ReadConfigLine(file, &latitude) &&
        ReadConfigLine(file, &longitude) &&
        ReadConfigLine(file, &name);
    std::fclose(file);

    const bool canada = country == "CA";
    double lat = 0.0;
    double lon = 0.0;
    if (!readSuccess || version != "MIIWEATHER1" ||
        (country != "CA" && country != "US") ||
        canada != expectedCanada ||
        !IsValidPostalCode(postalCode, canada) ||
        !ParseCoordinate(latitude, &lat, -90.0, 90.0) ||
        !ParseCoordinate(longitude, &lon, -180.0, 180.0) ||
        name.empty()) {
        return SavedLocationLoadResult::Invalid;
    }

    saved->canada = canada;
    saved->postalCode = postalCode;
    saved->name = name;
    saved->latitude = lat;
    saved->longitude = lon;
    return SavedLocationLoadResult::Loaded;
}

static bool SaveMiiLocation(const AccountMiiProfile& profile, const std::string& sdRoot,
                            bool canada, const std::string& postalCode,
                            const WeatherLocation& location, const std::string& name) {
    if (!IsValidPostalCode(postalCode, canada) || name.empty() ||
        name.size() >= 150 || name.find_first_of("\r\n") != std::string::npos ||
        !EnsureProfileDirectory(sdRoot)) {
        return false;
    }

    const std::string path = GetProfileSettingsPath(profile, sdRoot);
    if (path.empty()) return false;
    const std::string temporaryPath = path + ".tmp";
    const std::string backupPath = path + ".bak";
    FILE* file = std::fopen(temporaryPath.c_str(), "w");
    if (!file) return false;

    const bool writeSuccess =
        std::fprintf(file, "MIIWEATHER1\n%s\n%s\n%.8f\n%.8f\n%s\n",
                     canada ? "CA" : "US", postalCode.c_str(),
                     location.lat, location.lon, name.c_str()) > 0;
    const bool closeSuccess = std::fclose(file) == 0;
    if (!writeSuccess || !closeSuccess) {
        std::remove(temporaryPath.c_str());
        return false;
    }

    std::remove(backupPath.c_str());
    const bool hadPreviousFile = std::rename(path.c_str(), backupPath.c_str()) == 0;
    if (!hadPreviousFile && errno != ENOENT) {
        std::remove(temporaryPath.c_str());
        return false;
    }
    if (std::rename(temporaryPath.c_str(), path.c_str()) != 0) {
        if (hadPreviousFile) std::rename(backupPath.c_str(), path.c_str());
        std::remove(temporaryPath.c_str());
        return false;
    }
    if (hadPreviousFile) std::remove(backupPath.c_str());
    return true;
}

static const char* DescribeCurlFailure(CURLcode result) {
    if (result == CURLE_PEER_FAILED_VERIFICATION) {
        return "TLS check failed - check the Wii U date/time";
    }
    if (result == CURLE_SSL_CACERT_BADFILE) {
        return "TLS certificate trust store could not be loaded";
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

LiveWeather FetchLiveWeather(const WeatherLocation& loc, bool networkConnected,
                            LoadingContext* loading = nullptr) {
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

    char url[512];
    std::snprintf(url, sizeof(url),
        "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
        "&current=temperature_2m,weather_code"
        "&daily=weather_code,temperature_2m_max,temperature_2m_min"
        "&temperature_unit=fahrenheit&timezone=auto",
        loc.lat, loc.lon);

    std::string response;
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteStringCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 4L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 6L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    if (loading && loading->renderer) {
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, LoadingProgressCallback);
        curl_easy_setopt(curl, CURLOPT_XFERINFODATA, loading);
    }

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

        size_t dailyPos = response.find("\"daily\"");
        if (dailyPos != std::string::npos) {
            const std::string daily = response.substr(dailyPos);
            std::array<double, 7> codes = {};
            std::array<double, 7> highs = {};
            std::array<double, 7> lows = {};
            size_t codeCount = 0;
            size_t highCount = 0;
            size_t lowCount = 0;
            size_t dateCount = 0;
            const bool hasCodes = JsonNumberArray(daily, "weather_code", codes.data(),
                                                   codes.size(), &codeCount);
            const bool hasHighs = JsonNumberArray(daily, "temperature_2m_max", highs.data(),
                                                   highs.size(), &highCount);
            const bool hasLows = JsonNumberArray(daily, "temperature_2m_min", lows.data(),
                                                  lows.size(), &lowCount);
            const bool hasDates = JsonStringArray(daily, "time", result.dailyDate.data(),
                                                   result.dailyDate.size(), &dateCount);
            if (hasCodes && hasHighs && hasLows && hasDates) {
                result.dayCount = std::min({codeCount, highCount, lowCount, dateCount,
                                            result.dailyCode.size()});
                for (size_t i = 0; i < result.dayCount; ++i) {
                    result.dailyCode[i] = static_cast<int>(codes[i]);
                    result.dailyHighF[i] = highs[i];
                    result.dailyLowF[i] = lows[i];
                }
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
    if (!IsValidPostalCode(postalCode, canada)) {
        *errorMessage = canada
            ? "Enter a valid letter-number-letter postal code."
            : "A US ZIP code must contain 5 digits.";
        return false;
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

static void RenderLoadingFrame(LoadingContext* context, float time) {
    if (!context || !context->renderer) return;
    SDL_Renderer* renderer = context->renderer;
    for (int y = 0; y < 720; y += 4) {
        const float ratio = static_cast<float>(y) / 720.0f;
        SDL_SetRenderDrawColor(renderer,
            static_cast<Uint8>(250 - ratio * 20),
            static_cast<Uint8>(253 - ratio * 16),
            255, 255);
        SDL_Rect band = { 0, y, 1280, 4 };
        SDL_RenderFillRect(renderer, &band);
    }

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    for (int i = 0; i < 12; ++i) {
        const float phase = time * (0.24f + (i % 4) * 0.04f) + i * 0.73f;
        const int x = static_cast<int>(std::fmod(i * 137.0f +
            std::sin(phase) * 35.0f + 1280.0f, 1280.0f));
        const int y = 120 + static_cast<int>(std::fmod(i * 83.0f +
            std::sin(phase * 0.8f) * 24.0f + 540.0f, 540.0f));
        const int radius = 9 + (i % 4) * 7;
        SDL_SetRenderDrawColor(renderer, 105, 202, 241, 42);
        NintendoMiiPresenter::DrawFilledCircle(renderer, x, y, radius);
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 95);
        SDL_RenderDrawLine(renderer, x - radius / 2, y - radius / 2,
                           x + radius / 2, y - radius / 2);
    }

    const int centerX = 640;
    const int centerY = 335;
    for (int i = 0; i < 16; ++i) {
        const float angle = time * 1.7f + i * (6.2831853f / 16.0f);
        const float pulse = 0.72f + 0.28f * std::sin(time * 4.0f - i * 0.45f);
        const int radius = 76;
        const int x = centerX + static_cast<int>(std::cos(angle) * radius);
        const int y = centerY + static_cast<int>(std::sin(angle) * radius);
        const int dotRadius = 4 + static_cast<int>(pulse * 5.0f);
        SDL_SetRenderDrawColor(renderer, 18, static_cast<Uint8>(140 + pulse * 90),
                               235, 255);
        NintendoMiiPresenter::DrawFilledCircle(renderer, x, y, dotRadius);
    }
    DrawText(renderer, context->font, "Connecting...", centerX, centerY + 105,
             { 42, 99, 151, 255 }, true);
    SDL_RenderPresent(renderer);
}

static int LoadingProgressCallback(void* context, curl_off_t, curl_off_t,
                                   curl_off_t, curl_off_t) {
    auto* loading = static_cast<LoadingContext*>(context);
    if (!WHBProcIsRunning()) return 1;
    const Uint64 now = SDL_GetPerformanceCounter();
    const double frequency = static_cast<double>(SDL_GetPerformanceFrequency());
    const float elapsed = frequency > 0.0
        ? static_cast<float>(now - loading->startCounter) / static_cast<float>(frequency)
        : 0.0f;
    RenderLoadingFrame(loading, elapsed);
    return 0;
}

static const char* DayName(const std::string& date, size_t index) {
    static const char* names[] = { "SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT" };
    if (index == 0) return "TODAY";
    if (date.size() < 10) return "DAY";
    const int year = std::atoi(date.substr(0, 4).c_str());
    const int month = std::atoi(date.substr(5, 2).c_str());
    const int day = std::atoi(date.substr(8, 2).c_str());
    if (year < 1 || month < 1 || month > 12 || day < 1 || day > 31) return "DAY";
    static const int offsets[] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    const int adjustedYear = year - (month < 3 ? 1 : 0);
    const int weekday = (adjustedYear + adjustedYear / 4 - adjustedYear / 100 +
                         adjustedYear / 400 + offsets[month - 1] + day) % 7;
    return names[weekday];
}

static const char* ShortWeatherLabel(int code) {
    if (code == 0) return "CLEAR";
    if (code == 1 || code == 2) return "PARTLY CLOUDY";
    if (code == 3) return "CLOUDY";
    if (code == 45 || code == 48) return "FOG";
    if (code >= 51 && code <= 67) return "RAIN";
    if (code >= 71 && code <= 77 || code == 85 || code == 86) return "SNOW";
    if (code >= 80 && code <= 82) return "SHOWERS";
    if (code >= 95) return "STORM";
    return "WEATHER";
}

static void DrawWeatherIcon(SDL_Renderer* renderer, int code, int cx, int cy) {
    if (code == 0 || code == 1 || code == 2) {
        SDL_SetRenderDrawColor(renderer, 255, 210, 78, 255);
        NintendoMiiPresenter::DrawFilledCircle(renderer, cx, cy, 18);
        for (int ray = 0; ray < 8; ++ray) {
            const float angle = ray * 0.785398f;
            SDL_RenderDrawLine(renderer,
                cx + static_cast<int>(std::cos(angle) * 23),
                cy + static_cast<int>(std::sin(angle) * 23),
                cx + static_cast<int>(std::cos(angle) * 30),
                cy + static_cast<int>(std::sin(angle) * 30));
        }
    }

    if (code >= 51 && code <= 67 || code >= 80 && code <= 82 || code >= 95) {
        SDL_SetRenderDrawColor(renderer, 107, 183, 236, 255);
    } else if (code >= 71 && code <= 77 || code == 85 || code == 86) {
        SDL_SetRenderDrawColor(renderer, 237, 247, 255, 255);
    } else if (code != 0 && code != 1) {
        SDL_SetRenderDrawColor(renderer, 226, 239, 250, 255);
    } else {
        return;
    }

    NintendoMiiPresenter::DrawFilledCircle(renderer, cx - 15, cy + 12, 15);
    NintendoMiiPresenter::DrawFilledCircle(renderer, cx + 4, cy + 7, 19);
    NintendoMiiPresenter::DrawFilledCircle(renderer, cx + 20, cy + 13, 13);
    SDL_Rect cloudBase = { cx - 21, cy + 11, 43, 14 };
    SDL_RenderFillRect(renderer, &cloudBase);
    if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82) || code >= 95) {
        SDL_SetRenderDrawColor(renderer, 95, 196, 255, 255);
        for (int drop = 0; drop < 3; ++drop) {
            const int x = cx - 12 + drop * 12;
            SDL_RenderDrawLine(renderer, x, cy + 31, x - 4, cy + 39);
        }
    }
    if (code >= 71 && code <= 77) {
        SDL_SetRenderDrawColor(renderer, 245, 251, 255, 255);
        for (int flake = 0; flake < 3; ++flake) {
            const int x = cx - 12 + flake * 12;
            SDL_RenderDrawLine(renderer, x - 3, cy + 35, x + 3, cy + 35);
            SDL_RenderDrawLine(renderer, x, cy + 32, x, cy + 38);
        }
    }
}

static void DrawForecastBackground(SDL_Renderer* renderer, float time, int weatherCode) {
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    const bool storm = weatherCode >= 95;
    for (int y = 0; y < 720; y += 4) {
        const float ratio = static_cast<float>(y) / 720.0f;
        SDL_SetRenderDrawColor(renderer,
            static_cast<Uint8>((storm ? 13 : 53) + ratio * 25),
            static_cast<Uint8>((storm ? 34 : 145) + ratio * 37),
            static_cast<Uint8>((storm ? 76 : 215) + ratio * 32), 255);
        SDL_Rect band = { 0, y, 1280, 4 };
        SDL_RenderFillRect(renderer, &band);
    }

    if (!storm) {
        SDL_SetRenderDrawColor(renderer, 255, 235, 167, 20);
        for (int ray = -2; ray <= 2; ++ray) {
            const int x = 1010 + ray * 45;
            SDL_RenderDrawLine(renderer, 1070, 35, x, 480);
        }
    }

    for (int i = 0; i < 7; ++i) {
        const float drift = std::fmod(time * (9.0f + i * 2.5f) + i * 207.0f, 1500.0f);
        const int x = static_cast<int>(drift) - 110;
        const int y = 84 + (i % 4) * 70 + static_cast<int>(std::sin(time * 0.42f + i) * 12);
        const int scale = 15 + (i % 3) * 5;
        SDL_SetRenderDrawColor(renderer, 232, 247, 255, 48);
        NintendoMiiPresenter::DrawFilledEllipse(renderer, x, y, scale * 2, scale / 2);
        NintendoMiiPresenter::DrawFilledEllipse(renderer, x + scale, y - scale / 4,
                                                  scale, scale / 2);
    }

    const bool rainy = (weatherCode >= 51 && weatherCode <= 67) ||
                       (weatherCode >= 80 && weatherCode <= 82) || storm;
    const bool snowy = (weatherCode >= 71 && weatherCode <= 77) ||
                       weatherCode == 85 || weatherCode == 86;
    const int particleCount = rainy || snowy ? 46 : 14;
    SDL_SetRenderDrawColor(renderer, snowy ? 238 : 147,
                           snowy ? 249 : 212, 255, snowy ? 185 : 130);
    for (int i = 0; i < particleCount; ++i) {
        const float speed = snowy ? 36.0f + (i % 5) * 12.0f
                                  : rainy ? 180.0f + (i % 7) * 38.0f
                                          : 22.0f + (i % 4) * 11.0f;
        const float driftX = i * 113.0f + std::sin(time * 0.7f + i) * 22.0f +
                             std::fmod(time * (snowy ? 17.0f : 5.0f), 1280.0f) +
                             1280.0f;
        const int x = static_cast<int>(std::fmod(driftX, 1280.0f));
        const int y = static_cast<int>(std::fmod(i * 67.0f + time * speed, 730.0f));
        if (rainy) {
            SDL_RenderDrawLine(renderer, x, y, x - 4, y + 11);
        } else {
            const int radius = snowy ? 2 : 1;
            NintendoMiiPresenter::DrawFilledCircle(renderer, x, y, radius);
        }
    }

    for (int layer = 0; layer < 4; ++layer) {
        const int baseY = 535 + layer * 43;
        const int offset = static_cast<int>(std::sin(time * (0.15f + layer * 0.08f)) * 28);
        SDL_SetRenderDrawColor(renderer, 21 + layer * 9, 69 + layer * 12,
                               122 + layer * 13, 255);
        for (int x = 0; x < 1280; x += 8) {
            const int peak = static_cast<int>(std::sin((x + offset) * 0.009f + layer) * 20);
            SDL_Rect hillside = { x, baseY + peak, 9, 720 - baseY - peak };
            SDL_RenderFillRect(renderer, &hillside);
        }
    }
}

static void DrawReporterBox(SDL_Renderer* renderer, NintendoMiiPresenter& presenter,
                            TTF_Font* font, const std::string& name,
                            float time, int weatherCode) {
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 4, 23, 52, 100);
    SDL_Rect shadow = { 921, 458, 330, 245 };
    SDL_RenderFillRect(renderer, &shadow);
    SDL_SetRenderDrawColor(renderer, 225, 245, 255, 225);
    SDL_Rect frame = { 912, 448, 330, 245 };
    SDL_RenderFillRect(renderer, &frame);
    SDL_SetRenderDrawColor(renderer, 17, 61, 104, 235);
    SDL_Rect interior = { 918, 454, 318, 233 };
    SDL_RenderFillRect(renderer, &interior);
    SDL_SetRenderDrawColor(renderer, 129, 210, 255, 255);
    SDL_Rect gloss = { 918, 454, 318, 4 };
    SDL_RenderFillRect(renderer, &gloss);
    DrawText(renderer, font, name, 1077, 462, {215, 241, 255, 255}, true);

    const int bob = static_cast<int>(std::sin(time * 1.9f) * 3.0f);
    const int tilt = static_cast<int>(std::sin(time * 0.8f) * 4.0f);
    const int cx = 1076 + tilt;
    const int headY = 535 + bob;

    SDL_SetRenderDrawColor(renderer, 2, 21, 39, 125);
    NintendoMiiPresenter::DrawFilledEllipse(renderer, cx, 669, 94, 13);

    SDL_SetRenderDrawColor(renderer, presenter.shirtColor.r, presenter.shirtColor.g,
                           presenter.shirtColor.b, 255);
    NintendoMiiPresenter::DrawFilledEllipse(renderer, cx, 640 + bob, 75, 54);
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 160);
    SDL_RenderDrawLine(renderer, cx - 50, 622 + bob, cx + 50, 622 + bob);

    SDL_SetRenderDrawColor(renderer, presenter.skinColor.r, presenter.skinColor.g,
                           presenter.skinColor.b, 255);
    NintendoMiiPresenter::DrawFilledCircle(renderer, cx - 56, 613 + bob, 15);
    NintendoMiiPresenter::DrawFilledCircle(renderer, cx + 56, 613 + bob, 15);
    SDL_SetRenderDrawColor(renderer, presenter.skinColor.r, presenter.skinColor.g,
                           presenter.skinColor.b, 255);
    NintendoMiiPresenter::DrawFilledEllipse(renderer, cx, headY, 47, 50);
    SDL_SetRenderDrawColor(renderer, presenter.hairColor.r, presenter.hairColor.g,
                           presenter.hairColor.b, 255);
    NintendoMiiPresenter::DrawFilledEllipse(renderer, cx, headY - 39, 48, 18);
    NintendoMiiPresenter::DrawFilledCircle(renderer, cx - 29, headY - 37, 17);
    NintendoMiiPresenter::DrawFilledCircle(renderer, cx, headY - 45, 18);
    NintendoMiiPresenter::DrawFilledCircle(renderer, cx + 29, headY - 37, 17);

    const bool blink = std::fmod(time, 4.2f) < 0.13f;
    SDL_SetRenderDrawColor(renderer, presenter.eyeColor.r, presenter.eyeColor.g,
                           presenter.eyeColor.b, 255);
    if (blink) {
        SDL_RenderDrawLine(renderer, cx - 19, headY - 3, cx - 9, headY - 3);
        SDL_RenderDrawLine(renderer, cx + 9, headY - 3, cx + 19, headY - 3);
    } else {
        NintendoMiiPresenter::DrawFilledEllipse(renderer, cx - 14, headY - 4, 4, 7);
        NintendoMiiPresenter::DrawFilledEllipse(renderer, cx + 14, headY - 4, 4, 7);
    }
    SDL_SetRenderDrawColor(renderer, 245, 185, 190, 255);
    if (presenter.isTalking && presenter.mouthOpen) {
        NintendoMiiPresenter::DrawFilledEllipse(renderer, cx, headY + 19, 7, 9);
    } else if (weatherCode >= 51 && weatherCode <= 82 || weatherCode >= 95) {
        SDL_RenderDrawLine(renderer, cx - 9, headY + 21, cx, headY + 17);
        SDL_RenderDrawLine(renderer, cx, headY + 17, cx + 9, headY + 21);
    } else {
        SDL_RenderDrawLine(renderer, cx - 10, headY + 17, cx, headY + 22);
        SDL_RenderDrawLine(renderer, cx, headY + 22, cx + 10, headY + 17);
    }

    SDL_SetRenderDrawColor(renderer, 17, 43, 73, 255);
    SDL_Rect desk = { 934, 655, 285, 22 };
    SDL_RenderFillRect(renderer, &desk);
    SDL_SetRenderDrawColor(renderer, 146, 223, 255, 255);
    SDL_RenderDrawLine(renderer, 934, 655, 1219, 655);
}

static void DrawForecastCards(SDL_Renderer* renderer, TTF_Font* dayFont,
                              TTF_Font* tempFont, const LiveWeather& weather) {
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 4, 24, 55, 90);
    SDL_Rect shadow = { 32, 94, 1216, 347 };
    SDL_RenderFillRect(renderer, &shadow);
    SDL_SetRenderDrawColor(renderer, 231, 247, 255, 210);
    SDL_Rect panel = { 28, 88, 1216, 347 };
    SDL_RenderFillRect(renderer, &panel);
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 220);
    SDL_Rect shine = { 28, 88, 1216, 5 };
    SDL_RenderFillRect(renderer, &shine);
    DrawText(renderer, dayFont, "7-DAY FORECAST", 48, 98, {24, 68, 112, 255});

    const int left = 42;
    const int gap = 8;
    const int cardWidth = 164;
    const int cardY = 133;
    const int cardHeight = 274;
    for (size_t i = 0; i < 7; ++i) {
        const int x = left + static_cast<int>(i) * (cardWidth + gap);
        SDL_SetRenderDrawColor(renderer, 4, 26, 55, 75);
        SDL_Rect cardShadow = { x + 3, cardY + 5, cardWidth, cardHeight };
        SDL_RenderFillRect(renderer, &cardShadow);
        SDL_SetRenderDrawColor(renderer, 15, 66, 116, 235);
        SDL_Rect card = { x, cardY, cardWidth, cardHeight };
        SDL_RenderFillRect(renderer, &card);
        SDL_SetRenderDrawColor(renderer, 79, 170, 222, 255);
        SDL_Rect cardGloss = { x, cardY, cardWidth, 4 };
        SDL_RenderFillRect(renderer, &cardGloss);
        SDL_SetRenderDrawColor(renderer, 91, 156, 201, 150);
        SDL_RenderDrawLine(renderer, x + 10, cardY + 43, x + cardWidth - 10, cardY + 43);

        const std::string date = i < weather.dayCount ? weather.dailyDate[i] : "";
        DrawText(renderer, dayFont, DayName(date, i), x + cardWidth / 2, cardY + 13,
                 {255, 255, 255, 255}, true);
        const int code = i < weather.dayCount ? weather.dailyCode[i] : weather.wmoCode;
        if (weather.fetchSuccess) DrawWeatherIcon(renderer, code, x + cardWidth / 2, cardY + 98);
        const int high = i < weather.dayCount
            ? static_cast<int>(std::lround(weather.dailyHighF[i]))
            : static_cast<int>(std::lround(weather.tempF));
        const int low = i < weather.dayCount
            ? static_cast<int>(std::lround(weather.dailyLowF[i])) : high;
        char temperatures[32];
        if (weather.fetchSuccess) {
            std::snprintf(temperatures, sizeof(temperatures), "%d° / %d°", high, low);
        } else {
            std::snprintf(temperatures, sizeof(temperatures), "-- / --");
        }
        DrawText(renderer, tempFont, temperatures, x + cardWidth / 2, cardY + 166,
                 {255, 255, 255, 255}, true);
        DrawText(renderer, dayFont, weather.fetchSuccess ? ShortWeatherLabel(code) : "NO DATA",
                 x + cardWidth / 2, cardY + 224,
                 {195, 224, 247, 255}, true);
    }
}

static void DrawButtonBadge(SDL_Renderer* renderer, TTF_Font* font, const char* label,
                            const char* action, int x, int y) {
    SDL_SetRenderDrawColor(renderer, 7, 29, 61, 200);
    NintendoMiiPresenter::DrawFilledCircle(renderer, x, y, 15);
    SDL_SetRenderDrawColor(renderer, 90, 197, 255, 255);
    NintendoMiiPresenter::DrawFilledCircle(renderer, x, y, 12);
    DrawText(renderer, font, label, x, y - 8, {255, 255, 255, 255}, true);
    DrawText(renderer, font, action, x + 24, y - 8, {239, 250, 255, 255});
}

int main(int argc, char** argv) {
    WHBProcInit();
    WHBMountSdCard();
    nn::act::Initialize();
    nn::ac::Initialize();
    curl_global_init(CURL_GLOBAL_DEFAULT);

    std::vector<AccountMiiProfile> profiles = GetAccountMiiProfiles();
    const nn::act::SlotNo activeSlot = nn::act::GetSlotNo();
    if (profiles.empty()) {
        AccountMiiProfile fallback;
        if (!ReadAccountMiiProfile(activeSlot, &fallback, false)) {
            fallback.slot = activeSlot;
            fallback.id = MiiIdToHex(fallback.core, activeSlot);
        }
        profiles.push_back(fallback);
    }
    size_t selectedProfileIndex = 0;
    for (size_t i = 0; i < profiles.size(); ++i) {
        if (profiles[i].slot == activeSlot) {
            selectedProfileIndex = i;
            break;
        }
    }
    FFLiMiiDataCore miiCore = profiles[selectedProfileIndex].core;
    std::string miiName = profiles[selectedProfileIndex].name;
    uint8_t miiHeight = profiles[selectedProfileIndex].height;
    uint8_t miiBuild = profiles[selectedProfileIndex].build;
    bool miiIsFemale = miiCore.gender != 0;

    uint16_t countryId = profiles[selectedProfileIndex].countryId;
    uint16_t stateId = profiles[selectedProfileIndex].stateId;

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
    const char* sdMountPath = WHBGetSdCardMountPath();
    std::string sdRoot = sdMountPath ? sdMountPath : "";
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
    MiiVoice voice;
    const bool voiceReady = voice.Initialize();
    LiveWeather currentWx;
    std::string currentScript;
    bool isCanada = countryId == 18;
    WeatherLocation postalLocation = {};
    std::string postalLocationName;
    std::string postalCode;
    std::string postalMessage;
    std::string settingsMessage;
    bool postalSearchOpen = false;
    bool postalLocationActive = false;
    int postalKeySelection = 0;
    bool miiSelectorOpen = false;
    int miiSelectorSelection = static_cast<int>(selectedProfileIndex);
    LoadingContext loadingContext = { renderer, fontSmall, SDL_GetPerformanceCounter() };
    float animationTime = 0.0f;
    float forecastFade = 0.0f;

    auto TriggerForecastUpdate = [&]() {
        if (voiceReady) voice.Stop();
        forecastFade = 0.0f;
        const WeatherLocation& loc = postalLocationActive
            ? postalLocation : locations[currentLocIdx];
        loadingContext.startCounter = SDL_GetPerformanceCounter();
        RenderLoadingFrame(&loadingContext, 0.0f);
        currentWx = FetchLiveWeather(loc, HasNetworkAddress(), &loadingContext);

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
        if (voiceReady) {
            voice.Update(currentScript, VoiceMoodFromWmo(currentWx.wmoCode), 0.0f,
                         miiIsFemale);
        }
    };

    auto ApplySelectedProfile = [&](size_t profileIndex) {
        if (profileIndex >= profiles.size()) return;
        selectedProfileIndex = profileIndex;
        const AccountMiiProfile& profile = profiles[profileIndex];
        miiCore = profile.core;
        miiName = profile.name;
        miiHeight = profile.height;
        miiBuild = profile.build;
        miiIsFemale = miiCore.gender != 0;
        countryId = profile.countryId;
        stateId = profile.stateId;
        isCanada = countryId == 18;
        currentLocIdx = FindLocationIndexByNNID(countryId, stateId);
        presenter.SetMiiAppearance(miiCore);

        postalLocationActive = false;
        postalCode.clear();
        postalLocationName.clear();
        settingsMessage.clear();
        SavedMiiLocation savedLocation;
        const SavedLocationLoadResult loadResult =
            LoadSavedMiiLocation(profile, sdRoot, isCanada, &savedLocation);
        if (loadResult == SavedLocationLoadResult::Loaded) {
            postalCode = savedLocation.postalCode;
            postalLocationName = savedLocation.name;
            postalLocation = {
                static_cast<uint16_t>(savedLocation.canada ? 18 : 49), 0,
                postalLocationName.c_str(),
                savedLocation.latitude, savedLocation.longitude
            };
            postalLocationActive = true;
        } else if (loadResult == SavedLocationLoadResult::Invalid) {
            settingsMessage = "Saved location could not be loaded; using the profile region.";
        }

        voice.Stop();
        TriggerForecastUpdate();
    };

    ApplySelectedProfile(selectedProfileIndex);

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
                        if (!SaveMiiLocation(profiles[selectedProfileIndex], sdRoot,
                                             isCanada, postalCode, postalLocation,
                                             postalLocationName)) {
                            settingsMessage = "Location selected, but its Mii profile could not be saved to SD.";
                        } else {
                            settingsMessage.clear();
                        }
                        TriggerForecastUpdate();
                    }
                }
            } else if (miiSelectorOpen) {
                const int profileCount = static_cast<int>(profiles.size());
                if (vpad.trigger & (VPAD_BUTTON_UP | VPAD_BUTTON_LEFT)) {
                    miiSelectorSelection =
                        (miiSelectorSelection + profileCount - 1) % profileCount;
                } else if (vpad.trigger & (VPAD_BUTTON_DOWN | VPAD_BUTTON_RIGHT)) {
                    miiSelectorSelection = (miiSelectorSelection + 1) % profileCount;
                } else if (vpad.trigger & VPAD_BUTTON_A) {
                    miiSelectorOpen = false;
                    ApplySelectedProfile(static_cast<size_t>(miiSelectorSelection));
                } else if (vpad.trigger & VPAD_BUTTON_B) {
                    miiSelectorOpen = false;
                }
            } else if (vpad.trigger & VPAD_BUTTON_X) {
                miiSelectorOpen = true;
                miiSelectorSelection = static_cast<int>(selectedProfileIndex);
                settingsMessage.clear();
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

        animationTime += dt;
        if (voiceReady) {
            voice.Update(currentScript, VoiceMoodFromWmo(currentWx.wmoCode), dt,
                         miiIsFemale);
        }
        presenter.isTalking = voiceReady && voice.IsTalking();
        presenter.mouthOpen = presenter.isTalking;
        presenter.Update(dt);

        // Duck background music volume gently while Mii is talking
        if (bgm) {
            Mix_VolumeMusic(presenter.isTalking ? bgmVolumeDucked : bgmVolumeNormal);
        }

        // Render Scene + Forecast Channel UI Overlays
        DrawForecastBackground(renderer, animationTime, currentWx.wmoCode);
        DrawForecastCards(renderer, fontSmall, fontMedium, currentWx);
        DrawReporterBox(renderer, presenter, fontSmall, miiName,
                        animationTime, currentWx.wmoCode);

        // Top Translucent Header Bar
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, 8, 36, 73, 210);
        SDL_Rect topBar = { 28, 28, 1216, 58 };
        SDL_RenderFillRect(renderer, &topBar);

        const WeatherLocation& loc = postalLocationActive
            ? postalLocation : locations[currentLocIdx];
        DrawText(renderer, fontLarge, loc.name, 48, 35, {255, 255, 255, 255});

        char statusLine[128];
        if (!currentWx.networkConnected) {
            std::snprintf(statusLine, sizeof(statusLine), "%s", currentWx.statusText.c_str());
            DrawText(renderer, fontSmall, statusLine, 1218, 48, {255, 165, 150, 255}, true);
        } else if (currentWx.fetchSuccess) {
            std::snprintf(statusLine, sizeof(statusLine), "%.0f F  |  %s  |  Reporter: %s",
                currentWx.tempF, currentWx.description, miiName);
            DrawText(renderer, fontSmall, statusLine, 1218, 48, {165, 220, 255, 255}, true);
        } else {
            DrawText(renderer, fontSmall, currentWx.statusText, 1218, 48,
                     {255, 215, 110, 255}, true);
        }

        SDL_SetRenderDrawColor(renderer, 7, 28, 59, 190);
        SDL_Rect tickerBox = { 38, 465, 850, 156 };
        SDL_RenderFillRect(renderer, &tickerBox);

        SDL_SetRenderDrawColor(renderer, 106, 197, 245, 255);
        SDL_RenderDrawLine(renderer, 38, 465, 888, 465);
        DrawText(renderer, fontMedium, "LIVE WEATHER BRIEFING", 58, 480,
                 {160, 224, 255, 255});
        SDL_Rect tickerClip = { 54, 518, 810, 55 };
        SDL_RenderSetClipRect(renderer, &tickerClip);
        int tickerTextWidth = 0;
        if (fontMedium) TTF_SizeUTF8(fontMedium, currentScript.c_str(), &tickerTextWidth, nullptr);
        const int scrollRange = std::max(0, tickerTextWidth - 810);
        const float scrollCycle = static_cast<float>(scrollRange + 260);
        const int tickerOffset = std::min(scrollRange,
            static_cast<int>(std::fmod(animationTime * 22.0f, scrollCycle)));
        DrawText(renderer, fontMedium, currentScript, 58 - tickerOffset,
                 527, {255, 255, 255, 255});
        SDL_RenderSetClipRect(renderer, nullptr);
        DrawButtonBadge(renderer, fontSmall, "A", "Refresh", 72, 593);
        DrawButtonBadge(renderer, fontSmall, "X", "Mii", 278, 593);
        DrawButtonBadge(renderer, fontSmall, "Y", "ZIP", 467, 593);
        DrawText(renderer, fontSmall, "[L/R] Skip locations   [HOME] Exit", 650, 586,
                 {192, 220, 242, 255});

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
        if (miiSelectorOpen) {
            SDL_SetRenderDrawColor(renderer, 4, 12, 30, 235);
            SDL_Rect panel = { 300, 125, 680, 465 };
            SDL_RenderFillRect(renderer, &panel);
            DrawText(renderer, fontLarge, "Choose today's Mii",
                     640, 148, {255, 255, 255, 255}, true);
            DrawText(renderer, fontSmall, "Select an NNID account Mii; its ZIP setting is saved separately.",
                     640, 190, {180, 205, 240, 255}, true);
            for (size_t i = 0; i < profiles.size(); ++i) {
                const int y = 220 + static_cast<int>(i) * 27;
                if (static_cast<int>(i) == miiSelectorSelection) {
                    SDL_SetRenderDrawColor(renderer, 35, 115, 175, 255);
                    SDL_Rect selected = { 360, y - 2, 560, 26 };
                    SDL_RenderFillRect(renderer, &selected);
                }
                const std::string label =
                    (static_cast<int>(i) == miiSelectorSelection ? "> " : "  ") +
                    profiles[i].name;
                DrawText(renderer, fontMedium, label, 390, y, {255, 255, 255, 255});
            }
            DrawText(renderer, fontSmall, "D-pad: select   A: use Mii   B: cancel",
                     640, 555, {205, 220, 242, 255}, true);
        }
        if (!settingsMessage.empty()) {
            DrawText(renderer, fontSmall, settingsMessage, 640, 94,
                     {255, 215, 110, 255}, true);
        }

        if (forecastFade < 0.45f) {
            forecastFade = std::min(0.45f, forecastFade + dt);
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            const Uint8 alpha = static_cast<Uint8>(
                255.0f * (1.0f - forecastFade / 0.45f));
            SDL_SetRenderDrawColor(renderer, 245, 251, 255, alpha);
            SDL_Rect fade = { 0, 0, 1280, 720 };
            SDL_RenderFillRect(renderer, &fade);
        }

        SDL_RenderPresent(renderer);
    }

    voice.Stop();
    voice.Shutdown();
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
