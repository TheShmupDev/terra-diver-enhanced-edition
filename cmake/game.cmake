# The translated game and the machine implementation are linked into one executable.
set_source_files_properties("${SATURN_RUNTIME}/src/app/main.cpp" PROPERTIES COMPILE_DEFINITIONS "main=terra_saturn_main")
target_sources(saturn PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../src/main.cpp")
set_target_properties(saturn PROPERTIES OUTPUT_NAME TerraDiver)
if(SDL3_FOUND)
    target_sources(saturn PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../src/desktop/collection.cpp")
    target_compile_definitions(saturn PRIVATE TERRA_HAS_SDL)
    target_link_libraries(saturn SDL3::SDL3)
    target_include_directories(saturn PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/saturn-fonts")
    add_executable(terra_check_edition_controller EXCLUDE_FROM_ALL
        "${CMAKE_CURRENT_LIST_DIR}/../qa/edition_controller.cpp"
        "${CMAKE_CURRENT_BINARY_DIR}/saturn-fonts/inter_regular.h" "${CMAKE_CURRENT_BINARY_DIR}/saturn-fonts/inter_semibold.h")
    target_include_directories(terra_check_edition_controller PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/../src" "${CMAKE_CURRENT_BINARY_DIR}/saturn-fonts")
    include("${CMAKE_CURRENT_LIST_DIR}/launcher-art.cmake")
    terra_launcher_art(saturn terra_check_edition_controller)
    target_link_libraries(terra_check_edition_controller PRIVATE saturn_imgui Threads::Threads)
    add_executable(terra_check_collection EXCLUDE_FROM_ALL
        "${CMAKE_CURRENT_LIST_DIR}/../qa/collection.cpp" "${CMAKE_CURRENT_BINARY_DIR}/saturn-fonts/inter_regular.h")
    target_include_directories(terra_check_collection PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/saturn-fonts")
    target_link_libraries(terra_check_collection PRIVATE saturn_imgui)
    if(MINGW)
        target_link_options(terra_check_edition_controller PRIVATE -static)
        target_link_options(terra_check_collection PRIVATE -static)
    endif()
endif()
# Stage code is banked into one address range. Resolve register-indirect calls
# made by translated code against the stage image currently present in RAM.
# Only translated CPU loads incur the SH-2 bus wait. DMA and debugger reads
# share the underlying device implementation and keep their own clocks.
target_compile_definitions(recomp PRIVATE sh2_call=terra_call sh2_io_read=terra_cpu_io_read)
target_compile_definitions(saturn PRIVATE TERRA_MACHINE_BUS)
target_sources(recomp PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../src/sh2_issue.cpp")
target_include_directories(recomp PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../src" "${CMAKE_SOURCE_DIR}")
if(NOT terra_arcade)
    target_compile_definitions(recomp PRIVATE TERRA_SATURN_COMBAT)
endif()
foreach(target saturn selftest)
    target_sources(${target} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../src/overlay.cpp" "${CMAKE_CURRENT_LIST_DIR}/../src/oubu_homing.cpp")
    target_include_directories(${target} PRIVATE "${CMAKE_SOURCE_DIR}")
endforeach()
add_executable(terra_check_oubu EXCLUDE_FROM_ALL
    "${CMAKE_CURRENT_LIST_DIR}/../qa/oubu_locks.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/overlay.cpp" "${CMAKE_CURRENT_LIST_DIR}/../src/oubu_homing.cpp")
target_include_directories(terra_check_oubu PRIVATE "${CMAKE_SOURCE_DIR}")
target_link_libraries(terra_check_oubu PRIVATE saturn_core saturn_stub recomp)
foreach(target selftest terra_check_oubu)
    target_sources(${target} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../qa/stub_timing.cpp")
endforeach()
if(UNIX AND NOT APPLE)
    set_target_properties(saturn PROPERTIES BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "$ORIGIN/lib")
endif()
if(TARGET SDL3::SDL3-shared AND WIN32)
    add_custom_command(TARGET saturn POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:SDL3::SDL3-shared>" "$<TARGET_FILE_DIR:saturn>/SDL3.dll")
elseif(TARGET SDL3::SDL3-shared AND UNIX AND NOT APPLE)
    add_custom_command(TARGET saturn POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:saturn>/lib"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:SDL3::SDL3-shared>" "$<TARGET_FILE_DIR:saturn>/lib/libSDL3.so.0")
endif()

# Extend the pinned renderer in the build tree so multiple host toolchains can
# configure in parallel without modifying their shared submodule checkout.
find_package(Git REQUIRED)
function(terra_patch_runtime patch_name)
    set(patch "${CMAKE_CURRENT_LIST_DIR}/${patch_name}.patch")
    if(terra_arcade AND patch_name STREQUAL "raster")
        set(patch "${CMAKE_CURRENT_LIST_DIR}/raster-arcade-perf.patch")
    endif()
    set(staging "${CMAKE_CURRENT_BINARY_DIR}/terra-${patch_name}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${patch}")
    foreach(entry IN LISTS ARGN)
        string(REPLACE "|" ";" parts "${entry}")
        list(GET parts 0 target)
        list(GET parts 1 relative)
        if(IS_ABSOLUTE "${relative}")
            set(original "${relative}")
        else()
            set(original "${SATURN_RUNTIME}/src/${relative}")
        endif()
        get_filename_component(name "${relative}" NAME)
        configure_file("${original}" "${staging}/${name}" COPYONLY)
        get_target_property(sources ${target} SOURCES)
        list(REMOVE_ITEM sources "${original}")
        set_property(TARGET ${target} PROPERTY SOURCES "${sources}")
        target_sources(${target} PRIVATE "${staging}/${name}")
    endforeach()
    execute_process(COMMAND "${GIT_EXECUTABLE}" apply --no-index --unsafe-paths "${patch}"
                    WORKING_DIRECTORY "${staging}" COMMAND_ERROR_IS_FATAL ANY)
endfunction()

terra_patch_runtime(oubu "saturn_core|core/core.cpp" "saturn_machine|machine/state.cpp")
target_include_directories(saturn_core PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../src")
terra_patch_runtime(bios "saturn_machine|machine/bios.cpp")
terra_patch_runtime(scsp-envelope "saturn_machine|sound/scsp.cpp")
terra_patch_runtime(cdblock "saturn_machine|machine/cdblock.cpp" "saturn_machine|machine/scu.cpp")
terra_patch_runtime(divu "saturn_machine|machine/onchip.cpp")
terra_patch_runtime(mmio-time "saturn_machine|machine/mmio.cpp")
terra_patch_runtime(vdp2 "saturn_machine|video/vdp2.cpp")
target_include_directories(saturn_machine PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../src")
if(SDL3_FOUND)
    terra_patch_runtime(desktop "saturn_machine|machine/machine.cpp" "saturn_host|host/host.cpp" "saturn_host|host/launcher.cpp" "saturn_host|host/settings.cpp" "saturn_machine|machine/smpc.cpp" "saturn_machine|video/vdp1.cpp" "saturn_machine|video/video.cpp")
    if(SATURN_VDP1_GPL)
        terra_patch_runtime(raster "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-desktop/vdp1.cpp"
            "saturn_machine|video/vdp1_raster_gpl.inc")
        if(APPLE AND NOT terra_arcade)
            # Shipped Mac builds through 0.4.58 used the original rasterizer.
            option(TERRA_MAC_LEGACY_RASTER "Keep the earlier Mac renderer for old replays and fast drive" OFF)
            if(TERRA_MAC_LEGACY_RASTER)
                terra_patch_runtime(mac-saturn-replays
                    "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-raster/vdp1.cpp"
                    "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-raster/vdp1_raster_gpl.inc")
            endif()
        endif()
    endif()
    terra_patch_runtime(sample-phase "saturn_machine|machine/agent.cpp")
    if(NOT terra_arcade)
        terra_patch_runtime(scanout "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-desktop/video.cpp")
        terra_patch_runtime(scanout-compositor "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-vdp2/vdp2.cpp")
        terra_patch_runtime(saturn-options "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-scanout-compositor/vdp2.cpp")
        terra_patch_runtime(gameplay-hud-coverage "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-saturn-options/vdp2.cpp")
        terra_patch_runtime(hud-stock-capture "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-gameplay-hud-coverage/vdp2.cpp")
    endif()
    set(terra_desktop "${CMAKE_CURRENT_LIST_DIR}/../src/desktop")
    if(WIN32)
        enable_language(RC)
        set_target_properties(saturn PROPERTIES WIN32_EXECUTABLE TRUE)
        get_target_property(host_interfaces saturn_host INTERFACE_SOURCES)
        list(REMOVE_ITEM host_interfaces "${SATURN_RUNTIME}/src/host/windows/saturn.manifest")
        set_property(TARGET saturn_host PROPERTY INTERFACE_SOURCES "${host_interfaces}")
        target_sources(saturn PRIVATE "${terra_desktop}/TerraDiver.rc")
        target_include_directories(saturn PRIVATE "${terra_desktop}")
        if(MSVC)
            target_sources(saturn PRIVATE "${terra_desktop}/TerraDiver.manifest")
        endif()
    endif()
    include("${CMAKE_CURRENT_LIST_DIR}/crt-preset.cmake")
    set(crt_sources "${terra_desktop}/crt_filters.cpp" "${terra_desktop}/crt_lottes.cpp" "${terra_desktop}/crt_lottes_lite.cpp" "${terra_desktop}/crt_pvm.cpp" "${terra_desktop}/crt_royale.cpp")
    set(board_src "${CMAKE_CURRENT_LIST_DIR}/../setup")
    target_sources(saturn_host PRIVATE ${crt_sources}
        "${board_src}/replay_board.cpp" "${board_src}/replay_transport.cpp"
        "${board_src}/system_curl.cpp" "${board_src}/preferences.cpp")
    option(TERRA_D3D11_CRT "Build full-quality Direct3D 11 CRT shaders on Windows" ON)
    if(WIN32 AND TERRA_D3D11_CRT)
        set(gpu_crt_sources)
        set(gpu_crt_defs)
        foreach(filter lottes royale)
            set(source "${terra_desktop}/crt_${filter}_d3d11.cpp")
            if(EXISTS "${source}")
                string(TOUPPER "${filter}" upper_filter)
                list(APPEND gpu_crt_sources "${source}")
                list(APPEND gpu_crt_defs "TERRA_HAVE_${upper_filter}_D3D11")
            endif()
        endforeach()
        if(gpu_crt_sources)
            target_sources(saturn_host PRIVATE ${gpu_crt_sources})
            target_compile_definitions(saturn_host PRIVATE ${gpu_crt_defs})
            add_executable(terra_check_crt_gpu_sdl EXCLUDE_FROM_ALL
                "${CMAKE_CURRENT_LIST_DIR}/../qa/crt_gpu_sdl.cpp"
                ${crt_sources} ${gpu_crt_sources})
            target_include_directories(terra_check_crt_gpu_sdl PRIVATE
                "${terra_desktop}" "${CMAKE_CURRENT_BINARY_DIR}")
            target_compile_definitions(terra_check_crt_gpu_sdl PRIVATE ${gpu_crt_defs})
            target_link_libraries(terra_check_crt_gpu_sdl PRIVATE SDL3::SDL3 Threads::Threads)
            if("TERRA_HAVE_LOTTES_D3D11" IN_LIST gpu_crt_defs)
                add_executable(terra_check_lottes_gpu EXCLUDE_FROM_ALL
                    "${CMAKE_CURRENT_LIST_DIR}/../qa/lottes_d3d11.cpp" ${crt_sources}
                    "${terra_desktop}/crt_lottes_d3d11.cpp")
                target_include_directories(terra_check_lottes_gpu PRIVATE
                    "${terra_desktop}" "${CMAKE_CURRENT_BINARY_DIR}")
                target_link_libraries(terra_check_lottes_gpu PRIVATE Threads::Threads d3d11)
                if(MINGW)
                    target_link_options(terra_check_lottes_gpu PRIVATE -static)
                endif()
            endif()
        endif()
    endif()
    target_include_directories(saturn_host PRIVATE "${terra_desktop}" "${CMAKE_CURRENT_BINARY_DIR}")
    add_executable(terra_check_crt EXCLUDE_FROM_ALL
        "${CMAKE_CURRENT_LIST_DIR}/../qa/crt_filters.cpp" ${crt_sources})
    target_include_directories(terra_check_crt PRIVATE "${terra_desktop}" "${CMAKE_CURRENT_BINARY_DIR}")
    target_link_libraries(terra_check_crt PRIVATE Threads::Threads)
    if(MINGW)
        target_link_options(terra_check_crt PRIVATE -static)
    endif()
    if(WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 8)
        target_sources(saturn_host PRIVATE "${terra_desktop}/reflex.cpp")
        target_include_directories(saturn_host SYSTEM PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../vendor/nvapi")
    elseif(APPLE)
        enable_language(OBJCXX)
        target_sources(saturn_host PRIVATE "${terra_desktop}/metal_queue.mm" "${terra_desktop}/mac_escape.mm")
        target_link_libraries(saturn "-framework QuartzCore" "-framework Foundation" "-framework AppKit")
    endif()
endif()

# Replay captured video memory through the same scanout path as the desktop game.
set(snapshot_compositor "${CMAKE_CURRENT_BINARY_DIR}/terra-vdp2/vdp2.cpp")
if(SDL3_FOUND)
    set(snapshot_compositor "${CMAKE_CURRENT_BINARY_DIR}/terra-scanout-compositor/vdp2.cpp")
endif()
add_executable(terra_compare_layers EXCLUDE_FROM_ALL
    "${CMAKE_CURRENT_LIST_DIR}/../qa/compose_snapshot.cpp"
    "${snapshot_compositor}")
if(SDL3_FOUND)
    target_compile_definitions(terra_compare_layers PRIVATE TERRA_QA_SCANOUT)
    if(terra_arcade)
        target_compile_definitions(terra_compare_layers PRIVATE TERRA_QA_STV)
    endif()
endif()
target_include_directories(terra_compare_layers PRIVATE
    "$<TARGET_PROPERTY:saturn_machine,INCLUDE_DIRECTORIES>")
target_link_libraries(terra_compare_layers PRIVATE Threads::Threads)
if(NOT terra_arcade)
    set(smpc_source "machine/smpc.cpp")
    if(SDL3_FOUND)
        set(smpc_source "${CMAKE_CURRENT_BINARY_DIR}/terra-desktop/smpc.cpp")
    endif()
    terra_patch_runtime(backup "saturn|app/main.cpp" "saturn_machine|${smpc_source}"
        "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-bios/bios.cpp")
    terra_patch_runtime(saturn-interrupts "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-backup/bios.cpp")
    set(load_video "video/video.cpp")
    set(load_machine "machine/machine.cpp")
    if(SDL3_FOUND)
        set(load_video "${CMAKE_CURRENT_BINARY_DIR}/terra-scanout/video.cpp")
        set(load_machine "${CMAKE_CURRENT_BINARY_DIR}/terra-desktop/machine.cpp")
    endif()
    terra_patch_runtime(saturn-load "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-backup/smpc.cpp"
        "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-mmio-time/mmio.cpp"
        "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-divu/onchip.cpp"
        "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-cdblock/scu.cpp"
        "saturn_machine|sound/sound.cpp"
        "saturn_machine|${load_video}" "saturn_machine|${load_machine}")
    if(SDL3_FOUND)
        terra_patch_runtime(saturn-title-attract
            "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-saturn-load/video.cpp")
    endif()
    set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/terra-backup/main.cpp"
        PROPERTIES COMPILE_DEFINITIONS "main=terra_saturn_main")
endif()

add_executable(terra_check_vdp1_colour EXCLUDE_FROM_ALL
    "${CMAKE_CURRENT_LIST_DIR}/../qa/vdp1_colour.cpp")
add_executable(terra_check_ntsc_raster EXCLUDE_FROM_ALL
    "${CMAKE_CURRENT_LIST_DIR}/../qa/ntsc_raster.cpp")
add_executable(terra_check_scsp_audio EXCLUDE_FROM_ALL
    "${CMAKE_CURRENT_LIST_DIR}/../qa/scsp_audio.cpp"
    "${CMAKE_CURRENT_BINARY_DIR}/terra-scsp-envelope/scsp.cpp")
target_include_directories(terra_check_scsp_audio PRIVATE
    "$<TARGET_PROPERTY:saturn_machine,INCLUDE_DIRECTORIES>")
add_executable(terra_check_cd_drive EXCLUDE_FROM_ALL
    "${CMAKE_CURRENT_LIST_DIR}/../qa/cd_drive.cpp"
    "${CMAKE_CURRENT_BINARY_DIR}/terra-cdblock/cdblock.cpp")
target_include_directories(terra_check_cd_drive PRIVATE
    "$<TARGET_PROPERTY:saturn_machine,INCLUDE_DIRECTORIES>")
add_executable(terra_check_cd_dma EXCLUDE_FROM_ALL
    "${CMAKE_CURRENT_LIST_DIR}/../qa/cd_dma.cpp"
    "${CMAKE_CURRENT_BINARY_DIR}/terra-cdblock/scu.cpp")
target_include_directories(terra_check_cd_dma PRIVATE
    "$<TARGET_PROPERTY:saturn_machine,INCLUDE_DIRECTORIES>")
if(MINGW)
    foreach(target saturn terra_compare_layers)
        target_link_options(${target} PRIVATE -static-libgcc -static-libstdc++ -static)
    endforeach()
endif()

if(NOT terra_arcade)
    set(state_machine "${CMAKE_CURRENT_BINARY_DIR}/terra-saturn-load/machine.cpp")
    if(SDL3_FOUND)
        include("${CMAKE_CURRENT_LIST_DIR}/player-states.cmake")
    else()
        terra_patch_runtime(slave-boot "saturn_machine|${state_machine}")
    endif()
endif()
