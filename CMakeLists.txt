cmake_minimum_required(VERSION 3.13)
project(MiiWeather CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(SDL2 REQUIRED)
find_package(SDL2_mixer REQUIRED)
find_package(SDL2_ttf REQUIRED)
find_package(CURL REQUIRED)

file(READ "${CMAKE_SOURCE_DIR}/assets/ca-certificates.pem" TRUSTED_ROOTS_PEM)
configure_file(
    "${CMAKE_SOURCE_DIR}/src/trusted_roots.hpp.in"
    "${CMAKE_CURRENT_BINARY_DIR}/trusted_roots.hpp"
    @ONLY
)

# The Wii U portlibs SDL2_mixer config truncates -lstdc++ to -lstdc.
get_target_property(SDL2_MIXER_STATIC_LIBRARIES SDL2_mixer::SDL2_mixer-static INTERFACE_LINK_LIBRARIES)
if(SDL2_MIXER_STATIC_LIBRARIES)
    list(REMOVE_ITEM SDL2_MIXER_STATIC_LIBRARIES stdc)
    set_property(TARGET SDL2_mixer::SDL2_mixer-static
        PROPERTY INTERFACE_LINK_LIBRARIES "${SDL2_MIXER_STATIC_LIBRARIES}")
endif()

add_executable(MiiWeather
    src/main.cpp
    src/MiiVoice.cpp
)

target_include_directories(MiiWeather PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}")

target_link_libraries(MiiWeather
    SDL2_mixer::SDL2_mixer-static
    SDL2_ttf::SDL2_ttf-static
    SDL2::SDL2
    CURL::libcurl
    mbedtls
    mbedx509
    mbedcrypto
    z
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
