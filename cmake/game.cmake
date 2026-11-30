# The translated game and the machine implementation are linked into one executable.
set_source_files_properties("${SATURN_RUNTIME}/src/app/main.cpp" PROPERTIES COMPILE_DEFINITIONS "main=terra_saturn_main")
target_sources(saturn PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../src/main.cpp")
set_target_properties(saturn PROPERTIES OUTPUT_NAME TerraDiver)
if(SDL3_FOUND)
    target_compile_definitions(saturn PRIVATE TERRA_HAS_SDL)
    target_link_libraries(saturn SDL3::SDL3)
endif()
if(MINGW)
    target_link_options(saturn PRIVATE -static-libgcc -static-libstdc++ -static)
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
set(video_source "${SATURN_RUNTIME}/src/video/vdp2.cpp")
set(video_patch "${CMAKE_CURRENT_LIST_DIR}/vdp2.patch")
set(video_dir "${CMAKE_CURRENT_BINARY_DIR}/terra-video")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${video_patch}")
configure_file("${video_source}" "${video_dir}/vdp2.cpp" COPYONLY)
execute_process(COMMAND "${GIT_EXECUTABLE}" apply --no-index --unsafe-paths "${video_patch}"
                WORKING_DIRECTORY "${video_dir}" COMMAND_ERROR_IS_FATAL ANY)
get_target_property(machine_sources saturn_machine SOURCES)
list(REMOVE_ITEM machine_sources "${video_source}")
set_property(TARGET saturn_machine PROPERTY SOURCES "${machine_sources}")
target_sources(saturn_machine PRIVATE "${video_dir}/vdp2.cpp")
target_include_directories(saturn_machine PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../src")
