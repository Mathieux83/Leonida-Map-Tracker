cmake_minimum_required(VERSION 3.20)
project(LeonidaInteractiveMap LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if (MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# The research levels of build-fr/compile-local.cmd (LISEZMOI-FR.md), left out of the
# published build and of CI: cmake -DLEONIDA_RESEARCH=ON to get them.
option(LEONIDA_RESEARCH "Build with LMAP_RESEARCH, as compile-local.cmd does" OFF)

# One list of sources, libraries and flags for every target, the same as
# build-fr/compile-local.cmd and .github/workflows/build.yml.
set(LEONIDA_SOURCES
    native-overlay/src/dllmain.cpp
    native-overlay/src/vicehook_dyn.cpp
    native-overlay/src/native_map_cam.cpp
    native-overlay/src/minimap_cam.cpp
    native-overlay/src/config.cpp
    native-overlay/src/map_data.cpp
    native-overlay/src/game_sync.cpp
    native-overlay/src/ui_strings.cpp
    native-overlay/src/tile_manager.cpp
    native-overlay/src/input_controller.cpp
    native-overlay/src/ui_renderer.cpp
    native-overlay/src/overlay_window.cpp
    native-overlay/src/update_check.cpp
    native-overlay/src/marker_edits.cpp
    native-overlay/src/survey_index.cpp
    native-overlay/src/photo_view.cpp
    native-overlay/src/survey_store.cpp
    native-overlay/src/survey_recorder.cpp
    native-overlay/src/survey_desk.cpp
    native-overlay/src/game_capture.cpp
)
set(LEONIDA_TEST_SOURCES
    native-overlay/src/vicehook_dyn.cpp
    native-overlay/src/native_map_cam.cpp
    native-overlay/src/minimap_cam.cpp
    native-overlay/src/config.cpp
    native-overlay/src/map_data.cpp
    native-overlay/src/game_sync.cpp
    native-overlay/src/ui_strings.cpp
    native-overlay/src/tile_manager.cpp
    native-overlay/src/input_controller.cpp
    native-overlay/src/ui_renderer.cpp
    native-overlay/src/marker_edits.cpp
    native-overlay/src/survey_index.cpp
    native-overlay/src/photo_view.cpp
    native-overlay/src/game_capture.cpp
    native-overlay/src/survey_store.cpp
)
set(LEONIDA_LIBS
    user32 gdi32 d3d11 dxgi d2d1 dwrite dcomp windowscodecs winmm winhttp shell32 ole32 oleaut32 runtimeobject
)

function(leonida_target target)
    target_compile_definitions(${target} PRIVATE
        UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS
    )
    if (LEONIDA_RESEARCH)
        target_compile_definitions(${target} PRIVATE LMAP_RESEARCH)
    endif()
    if (MSVC)
        # /std:c++20 and /MT come from CMAKE_CXX_STANDARD and CMAKE_MSVC_RUNTIME_LIBRARY
        target_compile_options(${target} PRIVATE
            /utf-8 /W4 /wd4100 /wd4244 /wd4267 /wd4996 /EHsc
            $<$<CONFIG:Release>:/O2>
        )
    endif()
    target_link_libraries(${target} PRIVATE ${LEONIDA_LIBS})
endfunction()

# ==============================================================================
# Edition 1: Native Game Map Direct Overlay (LeonidaNativeMap.asi)
# ==============================================================================
add_library(LeonidaNativeMap SHARED ${LEONIDA_SOURCES})
set_target_properties(LeonidaNativeMap PROPERTIES
    PREFIX ""
    OUTPUT_NAME "LeonidaNativeMap"
    SUFFIX ".asi"
)
leonida_target(LeonidaNativeMap)
if (MSVC)
    target_compile_options(LeonidaNativeMap PRIVATE $<$<CONFIG:Release>:/GL>)
    target_link_options(LeonidaNativeMap PRIVATE
        $<$<CONFIG:Release>:/LTCG /OPT:REF /OPT:ICF>
    )
    # Only the surveys' pictures need them (game_capture.cpp): a system without them still loads the mod
    target_link_libraries(LeonidaNativeMap PRIVATE delayimp)
    target_link_options(LeonidaNativeMap PRIVATE /IGNORE:4199
        /DELAYLOAD:api-ms-win-core-winrt-l1-1-0.dll /DELAYLOAD:api-ms-win-core-winrt-error-l1-1-0.dll
        /DELAYLOAD:api-ms-win-core-winrt-error-l1-1-1.dll /DELAYLOAD:api-ms-win-core-winrt-string-l1-1-0.dll
        /DELAYLOAD:OLEAUT32.dll)
endif()

add_executable(leonida_native_verify
    native-overlay/tests/test_verify.cpp
    ${LEONIDA_TEST_SOURCES}
)
leonida_target(leonida_native_verify)
target_compile_definitions(leonida_native_verify PRIVATE
    LEONIDA_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets"
)
if (MSVC)
    target_link_options(leonida_native_verify PRIVATE /STACK:8388608)  # its main holds every test
endif()

add_executable(leonida_no_graphics_verify
    native-overlay/tests/test_no_graphics.cpp
    ${LEONIDA_TEST_SOURCES}
    native-overlay/src/overlay_window.cpp
    native-overlay/src/update_check.cpp
    native-overlay/src/survey_recorder.cpp
    native-overlay/src/survey_desk.cpp
)
leonida_target(leonida_no_graphics_verify)

enable_testing()
add_test(NAME leonida_native_verify
    COMMAND leonida_native_verify "${CMAKE_SOURCE_DIR}/assets"
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
add_test(NAME leonida_no_graphics_verify
    COMMAND leonida_no_graphics_verify "${CMAKE_SOURCE_DIR}/assets"
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

# Standalone tests with mock game and controller APIs.
if (WIN32)
    foreach(check IN ITEMS blips map_pad)
        add_executable(leonida_test_${check} native-overlay/tests/test_${check}.cpp)
        target_compile_definitions(leonida_test_${check} PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        if (MSVC)
            target_compile_options(leonida_test_${check} PRIVATE /utf-8)
        endif()
        add_test(NAME ${check} COMMAND leonida_test_${check})
    endforeach()
    if (MSVC)
        add_executable(leonida_test_surveys
            native-overlay/tests/test_surveys.cpp
            ${LEONIDA_TEST_SOURCES}
            native-overlay/src/survey_recorder.cpp
            native-overlay/src/survey_desk.cpp
        )
        target_compile_definitions(leonida_test_surveys PRIVATE
            LEONIDA_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets")
        leonida_target(leonida_test_surveys)
        add_test(NAME surveys COMMAND leonida_test_surveys)
    endif()
endif()
