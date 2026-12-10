# The cabinet uses the same native SH-2, SCSP and video runtime as Saturn.
set(terra_arcade TRUE)
include("${CMAKE_CURRENT_LIST_DIR}/game.cmake")
set(stv_src "${CMAKE_CURRENT_LIST_DIR}/../src/stv")
set(stv_patch "${CMAKE_CURRENT_LIST_DIR}/stv.patch")
set(stv_dir "${CMAKE_CURRENT_BINARY_DIR}/stv-runtime")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${stv_patch}")
function(stv_source target original name)
    get_target_property(items ${target} SOURCES)
    list(REMOVE_ITEM items "${original}")
    set_property(TARGET ${target} PROPERTY SOURCES "${items}")
    configure_file("${original}" "${stv_dir}/${name}" COPYONLY)
    target_sources(${target} PRIVATE "${stv_dir}/${name}")
endfunction()
stv_source(saturn_machine "${CMAKE_CURRENT_BINARY_DIR}/terra-bios/bios.cpp" bios.cpp)
stv_source(saturn_machine "${CMAKE_CURRENT_BINARY_DIR}/terra-divu/onchip.cpp" onchip.cpp)
stv_source(saturn_machine "${CMAKE_CURRENT_BINARY_DIR}/terra-desktop/smpc.cpp" smpc.cpp)
stv_source(saturn_machine "${CMAKE_CURRENT_BINARY_DIR}/terra-desktop/video.cpp" video.cpp)
stv_source(saturn_machine "${CMAKE_CURRENT_BINARY_DIR}/terra-vdp2/vdp2.cpp" vdp2.cpp)
stv_source(saturn_machine "${CMAKE_CURRENT_BINARY_DIR}/terra-desktop/machine.cpp" machine.cpp)
stv_source(saturn_machine "${CMAKE_CURRENT_BINARY_DIR}/terra-mmio-time/mmio.cpp" mmio.cpp)
stv_source(saturn_core "${CMAKE_CURRENT_BINARY_DIR}/terra-oubu/core.cpp" core.cpp)
stv_source(saturn_machine "${SATURN_RUNTIME}/src/sound/sound.cpp" sound.cpp)
stv_source(saturn "${SATURN_RUNTIME}/src/app/main.cpp" runtime_main.cpp)
execute_process(COMMAND "${GIT_EXECUTABLE}" apply --no-index --unsafe-paths "${stv_patch}"
    WORKING_DIRECTORY "${stv_dir}" COMMAND_ERROR_IS_FATAL ANY)
terra_patch_runtime(arcade-scanout "saturn_machine|${stv_dir}/video.cpp")
terra_patch_runtime(scanout-compositor "saturn_machine|${stv_dir}/vdp2.cpp")
terra_patch_runtime(gameplay-hud-coverage "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-scanout-compositor/vdp2.cpp")
terra_patch_runtime(hud-stock-capture "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-gameplay-hud-coverage/vdp2.cpp")
set_source_files_properties("${stv_dir}/runtime_main.cpp" PROPERTIES COMPILE_DEFINITIONS "main=terra_saturn_main")
get_target_property(sources saturn SOURCES)
list(REMOVE_ITEM sources "${CMAKE_CURRENT_LIST_DIR}/../src/main.cpp")
set_property(TARGET saturn PROPERTY SOURCES "${sources}")
target_sources(saturn PRIVATE "${stv_src}/main.cpp")
target_sources(saturn_machine PRIVATE "${stv_src}/board.cpp" "${stv_src}/cartridge.cpp" "${stv_src}/cabinet_io.cpp")
target_include_directories(saturn_machine PRIVATE "${stv_src}")
set_target_properties(saturn PROPERTIES OUTPUT_NAME TerraDiverSTV)
target_compile_definitions(terra_check_oubu PRIVATE TERRA_STV)
target_compile_definitions(saturn_core PRIVATE TERRA_STV)
target_compile_definitions(saturn PRIVATE TERRA_STV)
target_compile_definitions(saturn_host PRIVATE TERRA_STV)
target_compile_definitions(saturn_machine PRIVATE TERRA_ARCADE_VIDEO)

terra_patch_runtime(stv-timing "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-cdblock/scu.cpp"
    "saturn_machine|${stv_dir}/machine.cpp" "saturn_machine|${stv_dir}/onchip.cpp" "saturn_machine|${stv_dir}/mmio.cpp")
terra_patch_runtime(stv-bus "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-stv-timing/scu.cpp"
    "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-stv-timing/mmio.cpp"
    "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-stv-timing/machine.cpp"
    "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-arcade-scanout/video.cpp"
    "saturn_machine|${stv_dir}/smpc.cpp")
set(stv_vdp1_source "${CMAKE_CURRENT_BINARY_DIR}/terra-desktop/vdp1.cpp")
if(SATURN_VDP1_GPL)
    set(stv_vdp1_source "${CMAKE_CURRENT_BINARY_DIR}/terra-raster/vdp1.cpp")
    configure_file("${CMAKE_CURRENT_BINARY_DIR}/terra-raster/vdp1_raster_gpl.inc"
                   "${CMAKE_CURRENT_BINARY_DIR}/terra-stv-execution/vdp1_raster_gpl.inc" COPYONLY)
endif()
configure_file("${CMAKE_CURRENT_LIST_DIR}/../src/vdp1_schedule.inc"
               "${CMAKE_CURRENT_BINARY_DIR}/terra-stv-execution/vdp1_schedule.inc" COPYONLY)
terra_patch_runtime(stv-execution
    "recomp|${CMAKE_CURRENT_LIST_DIR}/../src/sh2_issue.cpp"
    "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-stv-bus/smpc.cpp"
    "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-stv-bus/scu.cpp"
    "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-stv-bus/video.cpp"
    "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-stv-timing/onchip.cpp"
    "saturn_machine|${stv_vdp1_source}"
)
target_include_directories(recomp PRIVATE "${SATURN_RUNTIME}/src/machine")
set(state_machine "${CMAKE_CURRENT_BINARY_DIR}/terra-stv-bus/machine.cpp")
target_compile_definitions(saturn_machine PRIVATE TERRA_STATE_ARCADE)
include("${CMAKE_CURRENT_LIST_DIR}/player-states.cmake")

add_executable(terra_check_stv_sprite_dma EXCLUDE_FROM_ALL
    "${CMAKE_CURRENT_LIST_DIR}/../qa/stv_sprite_dma.cpp"
    "${CMAKE_CURRENT_BINARY_DIR}/terra-stv-execution/scu.cpp")
target_compile_definitions(terra_check_stv_sprite_dma PRIVATE TERRA_STATE_ARCADE)
target_include_directories(terra_check_stv_sprite_dma PRIVATE
    "$<TARGET_PROPERTY:saturn_machine,INCLUDE_DIRECTORIES>")

get_target_property(stv_machine_sources saturn_machine SOURCES)
list(FILTER stv_machine_sources INCLUDE REGEX "/vdp1[.]cpp$")
add_executable(terra_check_stv_framebuffer EXCLUDE_FROM_ALL
    "${CMAKE_CURRENT_LIST_DIR}/../qa/stv_framebuffer.cpp" ${stv_machine_sources})
target_compile_definitions(terra_check_stv_framebuffer PRIVATE
    "$<TARGET_PROPERTY:saturn_machine,COMPILE_DEFINITIONS>")
target_include_directories(terra_check_stv_framebuffer PRIVATE
    "$<TARGET_PROPERTY:saturn_machine,INCLUDE_DIRECTORIES>")
