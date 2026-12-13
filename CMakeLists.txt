cmake_minimum_required(VERSION 3.20)
project(harpoon_mp LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)

# 1. SQLite3 (Amalgamation)
FetchContent_Declare(sqlite3 URL https://www.sqlite.org/2024/sqlite-amalgamation-3450200.zip)
FetchContent_MakeAvailable(sqlite3)
add_library(sqlite3_lib STATIC ${sqlite3_SOURCE_DIR}/sqlite3.c)
target_include_directories(sqlite3_lib PUBLIC ${sqlite3_SOURCE_DIR})
if(UNIX AND NOT APPLE)
    target_link_libraries(sqlite3_lib PUBLIC dl pthread)
endif()

# 2. ENet (UDP Multiplayer)
FetchContent_Declare(enet GIT_REPOSITORY https://github.com/lsalzman/enet.git GIT_TAG v1.3.18)
FetchContent_MakeAvailable(enet)
target_include_directories(enet PUBLIC ${enet_SOURCE_DIR}/include)

# 3. SDL2 + OpenGL + Dear ImGui
FetchContent_Declare(SDL2 GIT_REPOSITORY https://github.com/libsdl-org/SDL.git GIT_TAG release-2.30.2)
FetchContent_Declare(imgui GIT_REPOSITORY https://github.com/ocornut/imgui.git GIT_TAG v1.90.5)
FetchContent_MakeAvailable(SDL2 imgui)

find_package(OpenGL REQUIRED)

add_library(imgui_lib STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl2.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
)
target_include_directories(imgui_lib PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_link_libraries(imgui_lib PUBLIC SDL2::SDL2 OpenGL::GL)

# Shared Header Library
add_library(sim_core INTERFACE)
target_include_directories(sim_core INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/shared)

# Executable 1: Authoritative Headless Server
add_executable(sim_server server/main.cpp)
target_link_libraries(sim_server PRIVATE sim_core sqlite3_lib enet)

# Executable 2: NTDS Graphical Client
add_executable(sim_client client/main.cpp)
target_link_libraries(sim_client PRIVATE sim_core imgui_lib enet SDL2::SDL2main)

include(CTest)
if(BUILD_TESTING)
    add_executable(test_core tests/test_core.cpp)
    target_link_libraries(test_core PRIVATE sim_core sqlite3_lib)
    add_test(NAME core_safety COMMAND test_core)
endif()
if(BUILD_TESTING)
    add_executable(test_display_history tests/test_display_history.cpp)
    target_link_libraries(test_display_history PRIVATE sim_core)
    add_test(NAME display_history COMMAND test_display_history)
endif()
