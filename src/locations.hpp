#pragma once
#include <cstdint>
#include <vector>
#include <string>

struct WeatherLocation {
    uint16_t countryId; // Nintendo Country Code (49 = USA, 1 = Japan, 110 = UK, etc.)
    uint16_t stateId;   // Nintendo Subdivision Code (48 = Texas, etc.)
    const char* name;
    double lat;
    double lon;
};

// Complete U.S. States (including Texas) + Major World Countries
inline const std::vector<WeatherLocation>& GetWeatherLocations() {
    static const std::vector<WeatherLocation> locations = {
        // United States (Country ID 49) - Texas First as Default
        { 49, 48, "United States - Texas (Austin)",        30.2672,  -97.7431 },
        { 49,  1, "United States - Alabama",               32.3792,  -86.3077 },
        { 49,  2, "United States - Alaska",                58.3019, -134.4197 },
        { 49,  4, "United States - Arizona",               33.4484, -112.0740 },
        { 49,  5, "United States - Arkansas",              34.7465,  -92.2896 },
        { 49,  6, "United States - California",            38.5816, -121.4944 },
        { 49,  8, "United States - Colorado",              39.7392, -104.9903 },
        { 49,  9, "United States - Connecticut",           41.7658,  -72.6734 },
        { 49, 10, "United States - Delaware",              39.1582,  -75.5244 },
        { 49, 12, "United States - Florida",               30.4383,  -84.2807 },
        { 49, 13, "United States - Georgia",               33.7490,  -84.3880 },
        { 49, 15, "United States - Hawaii",                21.3069, -157.8583 },
        { 49, 16, "United States - Idaho",                 43.6150, -116.2023 },
        { 49, 17, "United States - Illinois",              39.7817,  -89.6501 },
        { 49, 18, "United States - Indiana",               39.7684,  -86.1581 },
        { 49, 19, "United States - Iowa",                  41.5868,  -93.6250 },
        { 49, 20, "United States - Kansas",                39.0473,  -95.6752 },
        { 49, 21, "United States - Kentucky",              38.2009,  -84.8733 },
        { 49, 22, "United States - Louisiana",             30.4515,  -91.1871 },
        { 49, 23, "United States - Maine",                 44.3106,  -69.7795 },
        { 49, 24, "United States - Maryland",              38.9784,  -76.4922 },
        { 49, 25, "United States - Massachusetts",         42.3601,  -71.0589 },
        { 49, 26, "United States - Michigan",              42.7325,  -84.5555 },
        { 49, 27, "United States - Minnesota",             44.9537,  -93.0900 },
        { 49, 28, "United States - Mississippi",           32.2988,  -90.1848 },
        { 49, 29, "United States - Missouri",              38.5767,  -92.1735 },
        { 49, 30, "United States - Montana",               46.5891, -112.0391 },
        { 49, 31, "United States - Nebraska",              40.8136,  -96.7026 },
        { 49, 32, "United States - Nevada",                39.1638, -119.7674 },
        { 49, 33, "United States - New Hampshire",         43.2081,  -71.5376 },
        { 49, 34, "United States - New Jersey",            40.2206,  -74.7597 },
        { 49, 35, "United States - New Mexico",            35.6870, -105.9378 },
        { 49, 36, "United States - New York",              42.6526,  -73.7562 },
        { 49, 37, "United States - North Carolina",        35.7796,  -78.6382 },
        { 49, 38, "United States - North Dakota",          46.8083, -100.7837 },
        { 49, 39, "United States - Ohio",                  39.9612,  -82.9988 },
        { 49, 40, "United States - Oklahoma",              35.4676,  -97.5164 },
        { 49, 41, "United States - Oregon",                44.9429, -123.0351 },
        { 49, 42, "United States - Pennsylvania",          40.2732,  -76.8867 },
        { 49, 44, "United States - Rhode Island",          41.8240,  -71.4128 },
        { 49, 45, "United States - South Carolina",        34.0007,  -81.0348 },
        { 49, 46, "United States - South Dakota",          44.3668, -100.3538 },
        { 49, 47, "United States - Tennessee",             36.1627,  -86.7816 },
        { 49, 49, "United States - Utah",                  40.7608, -111.8910 },
        { 49, 50, "United States - Vermont",               44.2601,  -72.5754 },
        { 49, 51, "United States - Virginia",              37.5407,  -77.4360 },
        { 49, 53, "United States - Washington",            47.0379, -122.9007 },
        { 49, 54, "United States - West Virginia",         38.3498,  -81.6326 },
        { 49, 55, "United States - Wisconsin",             43.0731,  -89.4012 },
        { 49, 56, "United States - Wyoming",               41.1400, -104.8202 },

        // International Countries
        {  1,  0, "Japan - Tokyo",                         35.6762,  139.6503 },
        { 18,  0, "Canada - Ottawa",                       45.4215,  -75.6972 },
        { 36,  0, "Mexico - Mexico City",                  19.4326,  -99.1332 },
        { 110, 0, "United Kingdom - London",               51.5072,   -0.1276 },
        { 77,  0, "France - Paris",                        48.8566,    2.3522 },
        { 78,  0, "Germany - Berlin",                      52.5200,   13.4050 },
        { 105, 0, "Spain - Madrid",                        40.4168,   -3.7038 },
        { 83,  0, "Italy - Rome",                          41.9028,   12.4964 },
        { 65,  0, "Australia - Sydney",                   -33.8688,  151.2093 },
        { 16,  0, "Brazil - Brasilia",                    -15.7975,  -47.8919 },
        { 136, 0, "South Korea - Seoul",                   37.5665,  126.9780 }
    };
    return locations;
}

// Finds the best matching index for the user's NNID/PNID country and state IDs
inline size_t FindLocationIndexByNNID(uint16_t countryId, uint16_t stateId) {
    const auto& locs = GetWeatherLocations();
    for (size_t i = 0; i < locs.size(); i++) {
        if (locs[i].countryId == countryId && locs[i].stateId == stateId) {
            return i;
        }
    }
    for (size_t i = 0; i < locs.size(); i++) {
        if (locs[i].countryId == countryId) {
            return i;
        }
    }
    return 0; // Default: United States - Texas
}
