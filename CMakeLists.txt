cmake_minimum_required(VERSION 3.24)
project(Sunset VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Link the MSVC C/C++ runtime statically, so testers don't need the
# Visual C++ Redistributable. Set before SDL so both use the same runtime.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Use an installed SDL3 if there is one, otherwise download and build it statically.
find_package(SDL3 CONFIG QUIET)
if(NOT SDL3_FOUND)
    include(FetchContent)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(SDL3
        URL https://github.com/libsdl-org/SDL/releases/download/release-3.2.10/SDL3-3.2.10.tar.gz
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_MakeAvailable(SDL3)
endif()

# Everything except main.cpp, shared by the app and the screensaver.
add_library(sunset_core STATIC
    src/canvas.cpp
    src/road.cpp
    src/scene_lang.cpp
    src/world.cpp
    src/renderer.cpp)
target_link_libraries(sunset_core PUBLIC SDL3::SDL3)

add_executable(sunset src/main.cpp)
set(SUNSET_TARGETS sunset_core sunset)

# Windows screensaver: the same program as a GUI-subsystem .scr that speaks the
# /s /p /c protocol. Named differently so its .pdb/.ilk don't clash with sunset's.
if(WIN32)
    add_executable(sunset_scr WIN32 src/main.cpp src/saver.rc)
    set_target_properties(sunset_scr PROPERTIES OUTPUT_NAME sunset-saver SUFFIX .scr)
    target_compile_definitions(sunset_scr PRIVATE SUNSET_SCREENSAVER=1)
    list(APPEND SUNSET_TARGETS sunset_scr)
endif()

foreach(t ${SUNSET_TARGETS})
    if(NOT t STREQUAL sunset_core)
        target_link_libraries(${t} PRIVATE sunset_core)
        # Development fallback: when there is no assets/ folder beside the exe, scene
        # files are read straight from the source tree, so edits hot-reload while running.
        target_compile_definitions(${t} PRIVATE SUNSET_ASSET_DIR="${CMAKE_SOURCE_DIR}/assets")
    endif()
    if(MSVC)
        target_compile_options(${t} PRIVATE /W4 /utf-8 /permissive-)
    else()
        target_compile_options(${t} PRIVATE -Wall -Wextra)
    endif()
endforeach()
if(MSVC)
    set_property(DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT sunset)
endif()

# ---- packaging: `cmake --build build --config Release --target package`
install(TARGETS sunset RUNTIME DESTINATION .)
if(WIN32)
    install(TARGETS sunset_scr RUNTIME DESTINATION .)
endif()
install(DIRECTORY assets/ DESTINATION assets)
install(FILES README.md DESTINATION .)
install(DIRECTORY docs/screenshots/ DESTINATION docs/screenshots)

set(CPACK_GENERATOR ZIP)
set(CPACK_PACKAGE_NAME sunset)
set(CPACK_PACKAGE_FILE_NAME "sunset-${PROJECT_VERSION}-win64")
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON)
include(CPack)
