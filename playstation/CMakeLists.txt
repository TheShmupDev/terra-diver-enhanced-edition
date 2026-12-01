cmake_minimum_required(VERSION 3.20)
project(TerraDiverSpecial LANGUAGES C CXX)
set(PSXRECOMP_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/psxrecomp")
set(PSX_RECOMP_UI OFF CACHE BOOL "" FORCE)
set(PSXRECOMP_REQUIRE_GAME_C ON CACHE BOOL "" FORCE)
include("${PSXRECOMP_ROOT}/runtime/runtime.cmake")
psxrecomp_add_game_runtime(psx-runtime
    PRELOADED_MODS_DIR NONE
    WINDOW_TITLE "TerraDiverSpecial"
    DEFAULT_GAME_CONFIG_PATH "game.toml"
    MAX_PLAYERS 2
    GEN_MARKER "generated/SLPS_011.72_dispatch.c"
    GEN_FULL_GLOB "generated/SLPS_011.72_full_*.c"
    GAME_OVERLAY_STATIC_C "${CMAKE_CURRENT_SOURCE_DIR}/generated/overlays_static.c"
)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set_target_properties(psx-runtime PROPERTIES BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "$ORIGIN")
elseif(MINGW)
    target_link_options(psx-runtime PRIVATE -static)
endif()
