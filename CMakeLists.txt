cmake_minimum_required(VERSION 3.13)
project(MiiWeather CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(SDL2 REQUIRED)
find_package(CURL REQUIRED)

file(GLOB APP_SOURCES "src/*.cpp")
add_executable(MiiWeather ${APP_SOURCES})

target_include_directories(MiiWeather PRIVATE
    src
    "${DEVKITPRO}/portlibs/wiiu/include"
    "${DEVKITPRO}/portlibs/wiiu/include/SDL2"
)

target_link_directories(MiiWeather PRIVATE
    "${DEVKITPRO}/portlibs/wiiu/lib"
)

target_link_libraries(MiiWeather
    SDL2_mixer
    SDL2_image
    SDL2_ttf
    SDL2::SDL2
    modplug
    mpg123
    vorbisidec
    ogg
    harfbuzz
    freetype
    png
    jpeg
    bz2
    CURL::libcurl
    mbedtls
    mbedx509
    mbedcrypto
    z
    m
)

wut_create_rpx(MiiWeather)

if(EXISTS "${CMAKE_SOURCE_DIR}/Assets")
    set(ASSET_DIR "${CMAKE_SOURCE_DIR}/Assets")
else()
    set(ASSET_DIR "${CMAKE_SOURCE_DIR}/assets")
endif()

set(WUHB_ARGS
    NAME "MiiWeather"
    SHORTNAME "MiiWeather"
    AUTHOR "MiiWeather"
)

if(EXISTS "${ASSET_DIR}/icon.tga")
    list(APPEND WUHB_ARGS ICON "${ASSET_DIR}/icon.tga")
elseif(EXISTS "${ASSET_DIR}/icon.png")
    list(APPEND WUHB_ARGS ICON "${ASSET_DIR}/icon.png")
endif()

if(EXISTS "${ASSET_DIR}/bootTvTex.tga")
    list(APPEND WUHB_ARGS TV_IMAGE "${ASSET_DIR}/bootTvTex.tga")
elseif(EXISTS "${ASSET_DIR}/bootTvTex.png")
    list(APPEND WUHB_ARGS TV_IMAGE "${ASSET_DIR}/bootTvTex.png")
endif()

if(EXISTS "${ASSET_DIR}/bootDrcTex.tga")
    list(APPEND WUHB_ARGS DRC_IMAGE "${ASSET_DIR}/bootDrcTex.tga")
elseif(EXISTS "${ASSET_DIR}/bootDrcTex.png")
    list(APPEND WUHB_ARGS DRC_IMAGE "${ASSET_DIR}/bootDrcTex.png")
endif()

if(EXISTS "${ASSET_DIR}")
    list(APPEND WUHB_ARGS CONTENT "${ASSET_DIR}")
endif()

wut_create_wuhb(MiiWeather ${WUHB_ARGS})
