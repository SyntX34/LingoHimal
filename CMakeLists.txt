cmake_minimum_required(VERSION 3.20)

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/version.txt" LINGOHIMAL_VERSION_RAW)
string(STRIP "${LINGOHIMAL_VERSION_RAW}" LINGOHIMAL_VERSION)

project(
    LingoHimal
    VERSION "${LINGOHIMAL_VERSION}"
    DESCRIPTION "Offline intelligent language translator"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(LINGOHIMAL_BUILD_CLI "Build the command line interface" ON)
option(LINGOHIMAL_BUILD_GUI "Build the native desktop GUI" ON)
option(LINGOHIMAL_BUILD_TESTS "Build automated tests" ON)
option(LINGOHIMAL_ENABLE_SANITIZERS "Enable ASan and UBSan on supported compilers" OFF)
set(LINGOHIMAL_ONNXRUNTIME_ROOT "" CACHE PATH "Path to unpacked ONNX Runtime C++ SDK")

function(lingohimal_apply_warnings target_name)
    if(MSVC)
        target_compile_options(${target_name} PRIVATE /W4 /utf-8 /permissive-)
    else()
        target_compile_options(${target_name} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion)
    endif()

    if(LINGOHIMAL_ENABLE_SANITIZERS AND NOT MSVC)
        target_compile_options(${target_name} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(${target_name} PRIVATE -fsanitize=address,undefined)
    endif()
endfunction()

add_library(lingohimal_core STATIC
    src/common/utf8.cpp
    src/common/cancellation.cpp
    src/common/hardware_win.cpp
    src/language/language_detector.cpp
    src/audio/audio_devices_win.cpp
    src/models/model_manager.cpp
    src/speech/speech_pipeline.cpp
    src/translation/onnx_backend.cpp
    src/translation/translation_cache.cpp
    src/core/translation_engine.cpp
)

target_include_directories(lingohimal_core
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_compile_definitions(lingohimal_core
    PUBLIC
        LINGOHIMAL_VERSION="${LINGOHIMAL_VERSION}"
)

if(WIN32)
    target_link_libraries(lingohimal_core PUBLIC winmm dxgi)
endif()

if(LINGOHIMAL_ONNXRUNTIME_ROOT AND EXISTS "${LINGOHIMAL_ONNXRUNTIME_ROOT}/include/onnxruntime_cxx_api.h")
    target_include_directories(lingohimal_core PUBLIC "${LINGOHIMAL_ONNXRUNTIME_ROOT}/include")
    if(WIN32)
        target_link_libraries(lingohimal_core PUBLIC "${LINGOHIMAL_ONNXRUNTIME_ROOT}/lib/onnxruntime.lib")
    else()
        target_link_libraries(lingohimal_core PUBLIC "${LINGOHIMAL_ONNXRUNTIME_ROOT}/lib/libonnxruntime.so")
    endif()
    target_compile_definitions(lingohimal_core PUBLIC LINGOHIMAL_HAS_ONNXRUNTIME=1)
    message(STATUS "ONNX Runtime enabled from ${LINGOHIMAL_ONNXRUNTIME_ROOT}")
endif()

lingohimal_apply_warnings(lingohimal_core)

if(LINGOHIMAL_BUILD_CLI)
    add_executable(lingohimal
        src/cli/main.cpp
    )
    target_link_libraries(lingohimal PRIVATE lingohimal_core)
    lingohimal_apply_warnings(lingohimal)
endif()

if(LINGOHIMAL_BUILD_GUI AND WIN32)
    add_executable(lingohimal-gui WIN32
        src/gui/win32_main.cpp
        resources/windows/lingohimal.rc
    )
    target_link_libraries(lingohimal-gui PRIVATE lingohimal_core comctl32 shell32 ole32 dwmapi)
    if(MSVC)
        target_sources(lingohimal-gui PRIVATE resources/windows/lingohimal.manifest)
    endif()
    if(MINGW)
        target_link_options(lingohimal-gui PRIVATE -municode)
    endif()
    lingohimal_apply_warnings(lingohimal-gui)
endif()

if(LINGOHIMAL_BUILD_TESTS)
    enable_testing()
    add_executable(lingohimal_tests
        tests/unit/test_main.cpp
    )
    target_link_libraries(lingohimal_tests PRIVATE lingohimal_core)
    lingohimal_apply_warnings(lingohimal_tests)
    add_test(NAME lingohimal_unit_tests COMMAND lingohimal_tests)
endif()
