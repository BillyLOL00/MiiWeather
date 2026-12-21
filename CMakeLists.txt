cmake_minimum_required(VERSION 3.13)
project(MiiWeather CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include("${DEVKITPRO}/wut/share/wut.cmake" REQUIRED)

find_package(SDL2 REQUIRED)
find_package(SDL2_mixer REQUIRED)
find_package(SDL2_ttf REQUIRED)
find_package(CURL REQUIRED)

add_executable(MiiWeather
    src/main.cpp
)

target_include_directories(MiiWeather PRIVATE src)

target_link_libraries(MiiWeather
    SDL2::SDL2
    SDL2_mixer::SDL2_mixer
    SDL2_ttf::SDL2_ttf
    CURL::libcurl
)

wut_create_rpx(MiiWeather)

set(WUHB_ARGS
    NAME "MiiWeather"
    SHORTNAME "MiiWeather"
    AUTHOR "MiiWeather"
)
if(EXISTS "${CMAKE_SOURCE_DIR}/assets/icon.png")
    list(APPEND WUHB_ARGS ICON "${CMAKE_SOURCE_DIR}/assets/icon.png")
endif()
if(EXISTS "${CMAKE_SOURCE_DIR}/assets/bootTvTex.png")
    list(APPEND WUHB_ARGS TVSPLASH "${CMAKE_SOURCE_DIR}/assets/bootTvTex.png")
endif()

wut_create_wuhb(MiiWeather ${WUHB_ARGS})
