cmake_minimum_required(VERSION 3.13)
project(MiiWeather CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(CURL REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2_DEPS REQUIRED sdl2 SDL2_ttf SDL2_mixer SDL2_image)

add_executable(MiiWeather
    src/main.cpp
)

target_include_directories(MiiWeather PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${SDL2_DEPS_INCLUDE_DIRS}
)

target_link_directories(MiiWeather PRIVATE
    ${SDL2_DEPS_LIBRARY_DIRS}
)

target_link_libraries(MiiWeather
    ${SDL2_DEPS_STATIC_LIBRARIES}
    harfbuzz
    freetype
    bz2
    png
    z
    CURL::libcurl
    mbedtls
    mbedx509
    mbedcrypto
    m
)

wut_create_rpx(MiiWeather)

wut_create_wuhb(MiiWeather
    CONTENT "${CMAKE_CURRENT_SOURCE_DIR}/assets"
    NAME "MiiWeather"
    SHORTNAME "MiiWeather"
    AUTHOR "PreMidgetU"
    ICON "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.tga"
    TVSPLASH "${CMAKE_CURRENT_SOURCE_DIR}/assets/BootTvTex.tga"
    DRCSPLASH "${CMAKE_CURRENT_SOURCE_DIR}/assets/bootDrcTex.tga"
)
