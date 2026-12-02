# Embed the English title artwork so the first-run launcher can show it before import.
function(terra_launcher_art)
    set(art "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../src/desktop/terra-diver-logo.bmp")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${art}")
    file(READ "${art}" pixels HEX)
    string(REGEX REPLACE "(..)" "0x\\1," pixels "${pixels}")
    set(folder "${CMAKE_CURRENT_BINARY_DIR}/launcher-art")
    file(GENERATE OUTPUT "${folder}/terra_logo_bmp.h" CONTENT
        "#pragma once\nstatic constexpr unsigned char terra_logo_bmp[] = {${pixels}};\n")
    foreach(target IN LISTS ARGN)
        target_include_directories(${target} PRIVATE "${folder}")
    endforeach()
endfunction()
