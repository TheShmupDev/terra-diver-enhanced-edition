target_compile_definitions(saturn_machine PRIVATE TERRA_PLAYER_STATES)
target_include_directories(saturn_host PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../src")
terra_patch_runtime(slave-boot "saturn_machine|${state_machine}")
terra_patch_runtime(player-states
    "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-slave-boot/machine.cpp"
    "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-oubu/state.cpp"
    "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-sample-phase/agent.cpp"
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-desktop/settings.cpp"
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-desktop/host.cpp")

terra_patch_runtime(online-rankings "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-player-states/host.cpp")

terra_patch_runtime(game-session
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-online-rankings/host.cpp"
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-player-states/settings.cpp"
    "saturn_machine|${CMAKE_CURRENT_BINARY_DIR}/terra-player-states/machine.cpp")

terra_patch_runtime(enhanced-menu "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-game-session/host.cpp")
terra_patch_runtime(pause-menu
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-desktop/launcher.cpp"
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-enhanced-menu/host.cpp"
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-game-session/settings.cpp")

terra_patch_runtime(desktop-playback "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-pause-menu/host.cpp")
terra_patch_runtime(difficulty-menu
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-desktop-playback/host.cpp"
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-pause-menu/settings.cpp")
terra_patch_runtime(input-delay-ui "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-difficulty-menu/host.cpp")
terra_patch_runtime(collision-overlay "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-input-delay-ui/host.cpp")
terra_patch_runtime(hud-menu
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-collision-overlay/host.cpp"
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-difficulty-menu/settings.cpp")
terra_patch_runtime(output-resolution "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-hud-menu/host.cpp")
terra_patch_runtime(rank-units
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-output-resolution/host.cpp"
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-hud-menu/settings.cpp")

terra_patch_runtime(picture-output-menu
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-rank-units/host.cpp")
terra_patch_runtime(next-extend-position
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-picture-output-menu/host.cpp"
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-rank-units/settings.cpp")

# Chain the renderer onto the host which already includes the HUD positions.
terra_patch_runtime(in-game-renderer
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-next-extend-position/host.cpp")

terra_patch_runtime(hud-menu-sections
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-in-game-renderer/host.cpp")

terra_patch_runtime(window-client-size
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-hud-menu-sections/host.cpp"
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-next-extend-position/settings.cpp")

terra_patch_runtime(aggregate-bomb-fixes
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-window-client-size/host.cpp"
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-window-client-size/settings.cpp")

terra_patch_runtime(fullscreen-resolution
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-aggregate-bomb-fixes/host.cpp")

terra_patch_runtime(renderer-save-on-choice
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-fullscreen-resolution/host.cpp")

terra_patch_runtime(fullscreen-cursor
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-renderer-save-on-choice/host.cpp")

terra_patch_runtime(fullscreen-shortcut
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-fullscreen-cursor/host.cpp")

terra_patch_runtime(point-hud
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-fullscreen-shortcut/host.cpp"
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-aggregate-bomb-fixes/settings.cpp")

terra_patch_runtime(slowdown-selector
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-point-hud/host.cpp")

terra_patch_runtime(fps-counter
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-slowdown-selector/host.cpp"
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-point-hud/settings.cpp")

terra_patch_runtime(point-crt-source
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-fps-counter/host.cpp")
terra_patch_runtime(hud-stock-menu "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-point-crt-source/host.cpp"
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-fps-counter/settings.cpp")

terra_patch_runtime(controller-menus "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-hud-stock-menu/host.cpp")

terra_patch_runtime(native-menu "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-controller-menus/host.cpp")

terra_patch_runtime(sound-buffer
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-native-menu/host.cpp"
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-hud-stock-menu/settings.cpp")

terra_patch_runtime(lock-on-points
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-sound-buffer/host.cpp"
    "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-sound-buffer/settings.cpp")

option(TERRA_QA_SUBMIT_TRACE "Record SDL submission timing and audio queue counters in a QA build" OFF)
if(TERRA_QA_SUBMIT_TRACE)
    terra_patch_runtime(qa-submit-trace "saturn_host|${CMAKE_CURRENT_BINARY_DIR}/terra-lock-on-points/host.cpp")
    target_include_directories(saturn_host PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../qa")
endif()

add_executable(terra_check_settings EXCLUDE_FROM_ALL
    "${CMAKE_CURRENT_LIST_DIR}/../qa/unified_game_settings.cpp"
    "${CMAKE_CURRENT_BINARY_DIR}/terra-lock-on-points/settings.cpp")
target_include_directories(terra_check_settings PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../src" "${SATURN_RUNTIME}/src/host")
