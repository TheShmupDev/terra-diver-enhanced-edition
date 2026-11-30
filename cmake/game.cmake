# The translated game and the machine implementation are linked into one executable.
set_source_files_properties("${SATURN_RUNTIME}/src/app/main.cpp" PROPERTIES COMPILE_DEFINITIONS "main=terra_saturn_main")
target_sources(saturn PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../src/main.cpp")
set_target_properties(saturn PROPERTIES OUTPUT_NAME TerraDiver)
if(SDL3_FOUND)
    target_compile_definitions(saturn PRIVATE TERRA_HAS_SDL)
    target_link_libraries(saturn SDL3::SDL3)
endif()
# Stage code is banked into one address range. Resolve register-indirect calls
# made by translated code against the stage image currently present in RAM.
target_compile_definitions(recomp PRIVATE sh2_call=terra_call)
foreach(target saturn selftest)
    target_sources(${target} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../src/overlay.cpp")
    target_include_directories(${target} PRIVATE "${CMAKE_SOURCE_DIR}")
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
    set(staging "${CMAKE_CURRENT_BINARY_DIR}/terra-${patch_name}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${patch}")
    foreach(entry IN LISTS ARGN)
        string(REPLACE "|" ";" parts "${entry}")
        list(GET parts 0 target)
        list(GET parts 1 relative)
        set(original "${SATURN_RUNTIME}/src/${relative}")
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

terra_patch_runtime(bios "saturn_machine|machine/bios.cpp")
terra_patch_runtime(cdblock "saturn_machine|machine/cdblock.cpp" "saturn_machine|machine/scu.cpp")
terra_patch_runtime(divu "saturn_machine|machine/onchip.cpp")
terra_patch_runtime(vdp2 "saturn_machine|video/vdp2.cpp")
target_include_directories(saturn_machine PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../src")
if(SDL3_FOUND)
    terra_patch_runtime(desktop "saturn_host|host/host.cpp" "saturn_host|host/settings.cpp" "saturn_machine|machine/smpc.cpp" "saturn_machine|video/vdp1.cpp")
    set(terra_desktop "${CMAKE_CURRENT_LIST_DIR}/../src/desktop")
    target_include_directories(saturn_host PRIVATE "${terra_desktop}")
    if(WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 8)
        target_sources(saturn_host PRIVATE "${terra_desktop}/reflex.cpp")
        target_include_directories(saturn_host SYSTEM PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../vendor/nvapi")
    elseif(APPLE)
        enable_language(OBJCXX)
        target_sources(saturn_host PRIVATE "${terra_desktop}/metal_queue.mm")
        target_link_libraries(saturn "-framework QuartzCore" "-framework Foundation")
    endif()
endif()

# Optional original-disc QA, linked against the same compositor as the game.
add_executable(terra_compare_layers EXCLUDE_FROM_ALL
    "${CMAKE_CURRENT_LIST_DIR}/../qa/compose_snapshot.cpp"
    "${CMAKE_CURRENT_BINARY_DIR}/terra-vdp2/vdp2.cpp")
target_include_directories(terra_compare_layers PRIVATE
    "$<TARGET_PROPERTY:saturn_machine,INCLUDE_DIRECTORIES>")
target_link_libraries(terra_compare_layers PRIVATE Threads::Threads)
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
