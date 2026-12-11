cmake_minimum_required(VERSION 3.20)
project(TerraDiverSetup LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(SDL3 CONFIG REQUIRED)
find_package(Threads REQUIRED)
set(imgui "${CMAKE_CURRENT_LIST_DIR}/../vendor/saturn-recomp/runtime/third_party/imgui")
set(manifest "${CMAKE_CURRENT_LIST_DIR}/../disc-rev-a.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${manifest}")
file(READ "${manifest}" specs)
string(JSON count LENGTH "${specs}")
math(EXPR last "${count}-1")
set(entries "")
foreach(i RANGE ${last})
    foreach(key number bytes mode index sha1)
        string(JSON ${key} GET "${specs}" ${i} ${key})
    endforeach()
    string(APPEND entries "    {${number}, ${bytes}, \"${mode}\", ${index}, \"${sha1}\"},\n")
endforeach()
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/tracks.inc" CONTENT "${entries}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" release_version LIMIT_COUNT 1)
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/release_version.h"
     CONTENT "#pragma once\ninline constexpr char terra_version[] = \"${release_version}\";\n")
include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
# miniz 3.0.2 predates CMake 4's policy floor.
if(NOT DEFINED CMAKE_POLICY_VERSION_MINIMUM)
    set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
endif()
FetchContent_Declare(miniz
    URL https://codeload.github.com/richgel999/miniz/tar.gz/293d4db1b7d0ffee9756d035b9ac6f7431ef8492
    URL_HASH SHA256=27d99216e9127d1678085639f3059f6907a02c044e8a38392a39f96163ddbbf0)
FetchContent_MakeAvailable(miniz)
# Our English translation labels are independent of the imported PlayStation graphics.
set(translation "${CMAKE_CURRENT_LIST_DIR}/oubu-english.bin")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${translation}")
file(READ "${translation}" label_bytes HEX)
string(REGEX REPLACE "(..)" "0x\\1," label_bytes "${label_bytes}")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/oubu_english.inc" CONTENT "${label_bytes}")
add_library(terra_disc STATIC disc.cpp arcade.cpp oubu.cpp ps_disc.cpp)
target_link_libraries(terra_disc PRIVATE miniz)
target_include_directories(terra_disc PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
set(runtime "${CMAKE_CURRENT_LIST_DIR}/../vendor/saturn-recomp/runtime")
set(semibold "${runtime}/third_party/inter/Inter-SemiBold.ttf")
set(font_header "${CMAKE_CURRENT_BINARY_DIR}/inter_semibold.h")
add_custom_command(OUTPUT "${font_header}"
    COMMAND "${CMAKE_COMMAND}" "-DINPUT=${semibold}" "-DOUTPUT=${font_header}" -DNAME=inter_semibold -P "${runtime}/embed.cmake"
    DEPENDS "${semibold}" "${runtime}/embed.cmake" VERBATIM)
set(regular_header "${CMAKE_CURRENT_BINARY_DIR}/inter_regular.h")
set(regular "${runtime}/third_party/inter/Inter-Regular.ttf")
add_custom_command(OUTPUT "${regular_header}"
    COMMAND "${CMAKE_COMMAND}" "-DINPUT=${regular}" "-DOUTPUT=${regular_header}" -DNAME=inter_regular -P "${runtime}/embed.cmake"
    DEPENDS "${regular}" "${runtime}/embed.cmake" VERBATIM)
set(jp "${CMAKE_CURRENT_LIST_DIR}/launcher-jp.otf")
set(jp_header "${CMAKE_CURRENT_BINARY_DIR}/launcher_jp.h")
add_custom_command(OUTPUT "${jp_header}"
    COMMAND "${CMAKE_COMMAND}" "-DINPUT=${jp}" "-DOUTPUT=${jp_header}" -DNAME=terra_launcher_jp -P "${runtime}/embed.cmake"
    DEPENDS "${jp}" "${runtime}/embed.cmake" VERBATIM)
add_executable(TerraDiverSetup WIN32 "${font_header}" "${regular_header}" "${jp_header}"
    main.cpp launcher_update.cpp update_install.cpp preferences.cpp settings_reset.cpp system_curl.cpp
    replay_board.cpp replay_transport.cpp replay_online.cpp
    wizard.cpp wizard_controls.cpp wizard_import.cpp wizard_view.cpp wizard_controller_entry.cpp
    wizard_pages.cpp wizard_controls_page.cpp wizard_files_page.cpp
    wizard_replays.cpp wizard_replay_board.cpp wizard_scores.cpp
    "${imgui}/imgui.cpp" "${imgui}/imgui_draw.cpp" "${imgui}/imgui_tables.cpp" "${imgui}/imgui_widgets.cpp"
    "${imgui}/backends/imgui_impl_sdl3.cpp" "${imgui}/backends/imgui_impl_sdlrenderer3.cpp")
include("${CMAKE_CURRENT_LIST_DIR}/../cmake/launcher-art.cmake")
terra_launcher_art(TerraDiverSetup)
target_include_directories(TerraDiverSetup PRIVATE "${CMAKE_CURRENT_BINARY_DIR}" "${imgui}" "${imgui}/backends")
target_link_libraries(TerraDiverSetup PRIVATE SDL3::SDL3 terra_disc miniz Threads::Threads)
if(WIN32)
    enable_language(RC)
    set(desktop "${CMAKE_CURRENT_LIST_DIR}/../src/desktop")
    target_sources(TerraDiverSetup PRIVATE "${desktop}/TerraDiver.rc")
    target_include_directories(TerraDiverSetup PRIVATE "${desktop}")
    if(MSVC)
        target_compile_options(TerraDiverSetup PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/utf-8>)
        target_sources(TerraDiverSetup PRIVATE "${desktop}/TerraDiver.manifest")
    endif()
endif()
if(MINGW)
    target_link_options(TerraDiverSetup PRIVATE -static -static-libgcc -static-libstdc++)
elseif(UNIX AND NOT APPLE)
    set_target_properties(TerraDiverSetup PROPERTIES BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "$ORIGIN/Game/lib")
endif()
add_executable(terra_check_ps_import EXCLUDE_FROM_ALL ../qa/ps_disc_import.cpp)
target_link_libraries(terra_check_ps_import PRIVATE terra_disc)
add_executable(terra_check_upload_permissions EXCLUDE_FROM_ALL
    ../qa/replay_upload_permissions.cpp replay_board.cpp replay_transport.cpp replay_online.cpp preferences.cpp)
target_include_directories(terra_check_upload_permissions PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(terra_check_upload_permissions PRIVATE SDL3::SDL3)
add_executable(terra_check_launcher_update EXCLUDE_FROM_ALL
    ../qa/launcher_update.cpp launcher_update.cpp update_install.cpp system_curl.cpp)
target_include_directories(terra_check_launcher_update PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(terra_check_launcher_update PRIVATE SDL3::SDL3 Threads::Threads)
if(MINGW)
    target_link_options(terra_check_launcher_update PRIVATE -static -static-libgcc -static-libstdc++)
endif()

add_executable(terra_check_arcade_local_import EXCLUDE_FROM_ALL ../qa/arcade_local_import.cpp)
target_link_libraries(terra_check_arcade_local_import PRIVATE terra_disc)

add_executable(terra_check_launcher_renderer_choice EXCLUDE_FROM_ALL ../qa/launcher_renderer_choice.cpp preferences.cpp)
target_link_libraries(terra_check_launcher_renderer_choice PRIVATE SDL3::SDL3)
if(MINGW)
    target_link_options(terra_check_launcher_renderer_choice PRIVATE -static -static-libgcc -static-libstdc++)
endif()

add_executable(terra_check_launcher_layout EXCLUDE_FROM_ALL ../qa/launcher_layout.cpp)

# Private headless interaction check. Compile with item inspection hooks only in
# the test target; the shipped launcher is unchanged.
get_target_property(launcher_qa_sources TerraDiverSetup SOURCES)
list(FILTER launcher_qa_sources EXCLUDE REGEX "(^|/)(main|system_curl)[.]cpp$|[.](rc|manifest)$")
add_executable(terra_check_launcher_ui EXCLUDE_FROM_ALL
    ../qa/launcher_ui_interaction.cpp ${launcher_qa_sources})
target_compile_definitions(terra_check_launcher_ui PRIVATE IMGUI_ENABLE_TEST_ENGINE)
target_include_directories(terra_check_launcher_ui PRIVATE
    "$<TARGET_PROPERTY:TerraDiverSetup,INCLUDE_DIRECTORIES>")
target_link_libraries(terra_check_launcher_ui PRIVATE SDL3::SDL3 terra_disc miniz Threads::Threads)
if(APPLE)
    enable_language(OBJCXX)
    foreach(target TerraDiverSetup terra_check_launcher_ui)
        target_sources(${target} PRIVATE game_activation.mm)
        target_link_libraries(${target} PRIVATE "-framework AppKit")
    endforeach()
endif()
if(MSVC)
    target_compile_options(terra_check_launcher_ui PRIVATE /utf-8)
endif()
