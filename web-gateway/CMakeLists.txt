cmake_minimum_required(VERSION 3.20)
project(harpoon_web_gateway VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/WindowsSupport.cmake)
include(FetchContent)
# ENet after v1.3.18 (that one stops receiving after losses), pinned by commit because tags can be moved.
FetchContent_Declare(enet
    GIT_REPOSITORY https://github.com/lsalzman/enet.git
    GIT_TAG 5a9c537fd464b3c6d3c55e1d3bd47588faf71b42)
FetchContent_MakeAvailable(enet)
target_include_directories(enet PUBLIC ${enet_SOURCE_DIR}/include)
harpoon_configure_enet()

FetchContent_Declare(nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
    URL_HASH SHA256=d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d)
set(JSON_SystemInclude ON CACHE INTERNAL "") # Its own warnings are not ours to fix.
FetchContent_MakeAvailable(nlohmann_json)

if(NOT WIN32)
    find_package(OpenSSL REQUIRED)
endif()
find_package(Threads REQUIRED)

add_executable(harpoon_web_gateway src/main.cpp)
target_include_directories(harpoon_web_gateway PRIVATE ../shared)
target_link_libraries(harpoon_web_gateway PRIVATE enet nlohmann_json::nlohmann_json Threads::Threads
    $<IF:$<BOOL:${WIN32}>,bcrypt,OpenSSL::Crypto>)
harpoon_windows_executable(harpoon_web_gateway)
target_compile_definitions(harpoon_web_gateway PRIVATE HARPOON_WEB_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/../web-ui")
if(UNIX AND NOT APPLE)
    target_compile_definitions(harpoon_web_gateway PRIVATE _DEFAULT_SOURCE)
endif()
