# Instrument a dedicated QA build through CMAKE_PROJECT_INCLUDE.
function(terra_add_rank_probe)
    set_source_files_properties("${PSXRECOMP_ROOT}/runtime/src/psx_capture.c" PROPERTIES
        COMPILE_DEFINITIONS "psx_capture_vblank=terra_original_capture_vblank;psx_capture_input=terra_original_capture_input")
    target_sources(psx-runtime PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/rank_probe.c"
                                       "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/score_probe.c")
endfunction()
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    cmake_language(DEFER CALL terra_add_rank_probe)
endif()
