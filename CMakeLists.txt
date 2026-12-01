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

add_executable(sunset
    src/main.cpp
    src/canvas.cpp
    src/road.cpp
    src/scene_lang.cpp
    src/world.cpp
    src/renderer.cpp)

target_link_libraries(sunset PRIVATE SDL3::SDL3)

# Development fallback: when there is no assets/ folder beside the exe, scene
# files are read straight from the source tree, so edits hot-reload while running.
target_compile_definitions(sunset PRIVATE SUNSET_ASSET_DIR="${CMAKE_SOURCE_DIR}/assets")

if(MSVC)
    target_compile_options(sunset PRIVATE /W4 /utf-8 /permissive-)
    set_property(DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT sunset)
else()
    target_compile_options(sunset PRIVATE -Wall -Wextra)
endif()

# ---- packaging: `cmake --build build --config Release --target package`
install(TARGETS sunset RUNTIME DESTINATION .)
install(DIRECTORY assets/ DESTINATION assets)
install(FILES README.md DESTINATION .)
install(DIRECTORY docs/screenshots/ DESTINATION docs/screenshots)

set(CPACK_GENERATOR ZIP)
set(CPACK_PACKAGE_NAME sunset)
set(CPACK_PACKAGE_FILE_NAME "sunset-${PROJECT_VERSION}-win64")
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON)
include(CPack)
