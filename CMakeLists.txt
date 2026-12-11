cmake_minimum_required(VERSION 3.24)

project(PixelGame LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(FetchContent)

set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
    URL_HASH SHA256=d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(nlohmann_json)

FetchContent_Declare(
    raylib
    URL https://github.com/raysan5/raylib/archive/refs/tags/5.5.zip
    URL_HASH SHA256=00e8a7c85f7a5221e56ee8e4e1c6642b773eae73d29379a91c8ac5149e803f42
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(raylib)

add_executable(PixelGame
    src/main.cpp
    src/core/BackendClient.cpp
    src/core/Game.cpp
    src/core/Text.cpp
    src/entities/Player.cpp
    src/world/Map.cpp
)
target_include_directories(PixelGame PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(PixelGame PRIVATE raylib nlohmann_json::nlohmann_json)
if(WIN32)
    target_link_libraries(PixelGame PRIVATE winhttp)
endif()
target_compile_definitions(PixelGame PRIVATE
    PIXELGAME_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
    PIXELGAME_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets"
)

add_custom_command(
    TARGET PixelGame POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:PixelGame>/data"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/data/game_balance.json"
            "$<TARGET_FILE_DIR:PixelGame>/data/game_balance.json"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/assets"
            "$<TARGET_FILE_DIR:PixelGame>/assets"
)

if(MSVC)
    target_compile_options(PixelGame PRIVATE /W4 /permissive-)
else()
    target_compile_options(PixelGame PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
endif()
