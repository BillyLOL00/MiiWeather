cmake_minimum_required(VERSION 3.13)
project(MiiWeather CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(CURL REQUIRED)

add_executable(MiiWeather
    src/main.cpp
)

target_include_directories(MiiWeather PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${DEVKITPRO}/portlibs/wiiu/include
    ${DEVKITPRO}/portlibs/ppc/include
)

target_link_directories(MiiWeather PRIVATE
    ${DEVKITPRO}/portlibs/wiiu/lib
    ${DEVKITPRO}/portlibs/ppc/lib
)

target_link_libraries(MiiWeather
    SDL2_ttf
    freetype
    bz2
    png
    z
    SDL2_mixer
    mpg123
    SDL2_image
    jpeg
    webp
    SDL2
    CURL::libcurl
    mbedtls
    mbedx509
    mbedcrypto
    m
)

wut_create_rpx(MiiWeather)

wut_create_wuhb(MiiWeather
    ROMFS "${CMAKE_CURRENT_SOURCE_DIR}/assets"
    NAME "MiiWeather"
    SHORTNAME "MiiWeather"
    AUTHOR "PreMidgetU"
    ICON "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.tga"
    TVSPLASH "${CMAKE_CURRENT_SOURCE_DIR}/assets/BootTvTex.tga"
    DRCSPLASH "${CMAKE_CURRENT_SOURCE_DIR}/assets/bootDrcTex.tga"
)
