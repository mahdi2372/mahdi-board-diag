cmake_minimum_required(VERSION 3.24)
project(MAHDI_BOARD_DIAG VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(MAHDI_BUILD_TESTS "Build Catch2 unit and smoke tests" ON)
option(MAHDI_ENABLE_ONNX "Enable ONNX Runtime inference engine" ON)

if(NOT WIN32)
    message(FATAL_ERROR "MAHDI BOARD DIAG targets Windows 10/11 (Win32 + DirectX 11).")
endif()

include(FetchContent)

# Keep lean Win32 headers on internal targets without altering third-party Catch2/zlib entrypoints
add_compile_definitions(
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _CRT_SECURE_NO_WARNINGS
)

# 1. Dear ImGui (docking branch v1.90.9)
FetchContent_Declare(
    imgui
    URL https://github.com/ocornut/imgui/archive/refs/tags/v1.90.9-docking.tar.gz
)
FetchContent_MakeAvailable(imgui)

add_library(imgui_lib STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_dx11.cpp
)
target_include_directories(imgui_lib PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
)
target_link_libraries(imgui_lib PUBLIC d3d11 dxgi d3dcompiler)

# 2. ImPlot (v0.16)
FetchContent_Declare(
    implot
    URL https://github.com/epezent/implot/archive/refs/tags/v0.16.tar.gz
)
FetchContent_MakeAvailable(implot)

add_library(implot_lib STATIC
    ${implot_SOURCE_DIR}/implot.cpp
    ${implot_SOURCE_DIR}/implot_items.cpp
)
target_include_directories(implot_lib PUBLIC ${implot_SOURCE_DIR})
target_link_libraries(implot_lib PUBLIC imgui_lib)

# 3. nlohmann_json (v3.11.3)
FetchContent_Declare(
    nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
)
FetchContent_MakeAvailable(nlohmann_json)

# 4. SQLite3 Amalgamation (3.46.1) with FTS5
FetchContent_Declare(
    sqlite_amalg
    URL https://www.sqlite.org/2024/sqlite-amalgamation-3460100.zip
)
FetchContent_MakeAvailable(sqlite_amalg)

add_library(sqlite3_lib STATIC
    ${sqlite_amalg_SOURCE_DIR}/sqlite3.c
)
target_include_directories(sqlite3_lib PUBLIC ${sqlite_amalg_SOURCE_DIR})
target_compile_definitions(sqlite3_lib PUBLIC
    SQLITE_ENABLE_FTS5=1
    SQLITE_THREADSAFE=1
    SQLITE_DEFAULT_FOREIGN_KEYS=1
)

# 5. zlib (v1.3.1) for compressed PDF FlateDecode streams
set(ZLIB_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    zlib
    URL https://github.com/madler/zlib/archive/refs/tags/v1.3.1.tar.gz
)
FetchContent_MakeAvailable(zlib)
# zlibstatic target is provided by zlib CMakeLists
if(TARGET zlibstatic)
    set(MAHDI_ZLIB_TARGET zlibstatic)
    set(MAHDI_ZLIB_INCLUDE ${zlib_SOURCE_DIR} ${zlib_BINARY_DIR})
else()
    set(MAHDI_ZLIB_TARGET zlib)
    set(MAHDI_ZLIB_INCLUDE ${zlib_SOURCE_DIR} ${zlib_BINARY_DIR})
endif()

# 6. ONNX Runtime (DirectML + CPU) - Prebuilt Microsoft NuGet layout in third_party/onnxruntime
set(ORT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/onnxruntime" CACHE PATH "Path to extracted ONNX Runtime SDK")
set(MAHDI_HAS_ONNXRUNTIME OFF)
if(MAHDI_ENABLE_ONNX AND EXISTS "${ORT_ROOT}/include/onnxruntime_cxx_api.h" AND EXISTS "${ORT_ROOT}/lib/onnxruntime.lib")
    message(STATUS "ONNX Runtime found at ${ORT_ROOT}")
    set(MAHDI_HAS_ONNXRUNTIME ON)
    add_library(onnxruntime_sdk SHARED IMPORTED)
    set_target_properties(onnxruntime_sdk PROPERTIES
        IMPORTED_LOCATION "${ORT_ROOT}/bin/onnxruntime.dll"
        IMPORTED_IMPLIB "${ORT_ROOT}/lib/onnxruntime.lib"
        INTERFACE_INCLUDE_DIRECTORIES "${ORT_ROOT}/include"
    )
else()
    message(STATUS "ONNX Runtime SDK not found at ${ORT_ROOT}; building with runtime model-loader disabled fallback.")
endif()

# Core Engine Library (shared between GUI EXE and Catch2 tests)
file(GLOB_RECURSE CORE_ENGINE_SOURCES CONFIGURE_DEPENDS
    src/core/*.cpp
    src/hal/*.cpp
    src/db/*.cpp
    src/engines/*.cpp
    src/vision/*.cpp
    src/report/*.cpp
)

add_library(mahdi_core STATIC ${CORE_ENGINE_SOURCES})
target_compile_definitions(mahdi_core PUBLIC UNICODE _UNICODE)
target_include_directories(mahdi_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${MAHDI_ZLIB_INCLUDE}
)
target_link_libraries(mahdi_core PUBLIC
    imgui_lib
    implot_lib
    nlohmann_json::nlohmann_json
    sqlite3_lib
    ${MAHDI_ZLIB_TARGET}
    d3d11
    dxgi
    setupapi
    winusb
    mf
    mfplat
    mfreadwrite
    mfuuid
    windowscodecs
    ole32
    oleaut32
    uuid
    bcrypt
    dbghelp
    shell32
    comdlg32
)

if(MAHDI_HAS_ONNXRUNTIME)
    target_compile_definitions(mahdi_core PUBLIC MAHDI_HAS_ONNXRUNTIME=1)
    target_link_libraries(mahdi_core PUBLIC onnxruntime_sdk)
endif()

if(MSVC)
    target_compile_options(mahdi_core PRIVATE /W4 /permissive- /utf-8 /EHsc /MP)
endif()

# UI & Desktop Application Target
file(GLOB_RECURSE UI_AND_APP_SOURCES CONFIGURE_DEPENDS
    src/app/*.cpp
    src/ui/*.cpp
)

add_executable(MAHDI_BOARD_DIAG WIN32 ${UI_AND_APP_SOURCES})
target_link_libraries(MAHDI_BOARD_DIAG PRIVATE mahdi_core)
if(MSVC)
    target_compile_options(MAHDI_BOARD_DIAG PRIVATE /W4 /permissive- /utf-8 /EHsc /MP)
    target_link_options(MAHDI_BOARD_DIAG PRIVATE /SUBSYSTEM:WINDOWS)
endif()

# Copy config, drivers, and ONNX/DirectML DLLs to runtime output directory
add_custom_command(TARGET MAHDI_BOARD_DIAG POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/config"
        "$<TARGET_FILE_DIR:MAHDI_BOARD_DIAG>/config"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/drivers"
        "$<TARGET_FILE_DIR:MAHDI_BOARD_DIAG>/drivers"
)

if(MAHDI_HAS_ONNXRUNTIME)
    add_custom_command(TARGET MAHDI_BOARD_DIAG POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${ORT_ROOT}/bin/onnxruntime.dll"
            "$<TARGET_FILE_DIR:MAHDI_BOARD_DIAG>/onnxruntime.dll"
    )
    if(EXISTS "${ORT_ROOT}/bin/DirectML.dll")
        add_custom_command(TARGET MAHDI_BOARD_DIAG POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${ORT_ROOT}/bin/DirectML.dll"
                "$<TARGET_FILE_DIR:MAHDI_BOARD_DIAG>/DirectML.dll"
        )
    endif()
endif()

# Unit, Integration, and Headless DX11 Smoke Tests
if(MAHDI_BUILD_TESTS)
    enable_testing()
    FetchContent_Declare(
        Catch2
        URL https://github.com/catchorg/Catch2/archive/refs/tags/v3.7.1.tar.gz
    )
    FetchContent_MakeAvailable(Catch2)

    file(GLOB TEST_SOURCES CONFIGURE_DEPENDS tests/*.cpp)
    add_executable(mahdi_tests ${TEST_SOURCES})
    target_link_libraries(mahdi_tests PRIVATE mahdi_core Catch2::Catch2)
    if(MSVC)
        target_compile_options(mahdi_tests PRIVATE /W4 /permissive- /utf-8 /EHsc /MP)
    endif()

    if(MAHDI_HAS_ONNXRUNTIME)
        add_custom_command(TARGET mahdi_tests POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${ORT_ROOT}/bin/onnxruntime.dll"
                "$<TARGET_FILE_DIR:mahdi_tests>/onnxruntime.dll"
        )
        if(EXISTS "${ORT_ROOT}/bin/DirectML.dll")
            add_custom_command(TARGET mahdi_tests POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${ORT_ROOT}/bin/DirectML.dll"
                    "$<TARGET_FILE_DIR:mahdi_tests>/DirectML.dll"
            )
        endif()
    endif()

    include(CTest)
    list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
    include(Catch)
    catch_discover_tests(mahdi_tests DISCOVERY_MODE PRE_TEST)
endif()
