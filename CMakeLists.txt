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
    list(APPEND WUHB_ARGS TVSPLASH "${ASSET_DIR}/bootTvTex.tga")
elseif(EXISTS "${ASSET_DIR}/bootTvTex.png")
    list(APPEND WUHB_ARGS TVSPLASH "${ASSET_DIR}/bootTvTex.png")
endif()

if(EXISTS "${ASSET_DIR}/bootDrcTex.tga")
    list(APPEND WUHB_ARGS DRCSPLASH "${ASSET_DIR}/bootDrcTex.tga")
elseif(EXISTS "${ASSET_DIR}/bootDrcTex.png")
    list(APPEND WUHB_ARGS DRCSPLASH "${ASSET_DIR}/bootDrcTex.png")
endif()

if(EXISTS "${ASSET_DIR}")
    list(APPEND WUHB_ARGS CONTENT "${ASSET_DIR}")
endif()

wut_create_wuhb(MiiWeather ${WUHB_ARGS})
