cmake_minimum_required(VERSION 3.20)
project(harpoon_mp LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

include(FetchContent)

# Existing SQLite dependency is retained because the carried-forward engine
# still contains its 2.1 database-loading code. The 2.2 schema is not defined yet.
FetchContent_Declare(sqlite3 URL https://www.sqlite.org/2024/sqlite-amalgamation-3450200.zip)
FetchContent_Declare(nlohmann_json URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz)
FetchContent_MakeAvailable(nlohmann_json)
FetchContent_MakeAvailable(sqlite3)
add_library(sqlite3_lib STATIC ${sqlite3_SOURCE_DIR}/sqlite3.c)
target_include_directories(sqlite3_lib PUBLIC ${sqlite3_SOURCE_DIR})
if(UNIX AND NOT APPLE)
    target_link_libraries(sqlite3_lib PUBLIC dl pthread)
endif()

FetchContent_Declare(enet GIT_REPOSITORY https://github.com/lsalzman/enet.git GIT_TAG v1.3.18)
FetchContent_MakeAvailable(enet)
target_include_directories(enet PUBLIC ${enet_SOURCE_DIR}/include)

find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets)

add_library(sim_core INTERFACE)
target_include_directories(sim_core INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/shared)
target_link_libraries(sim_core INTERFACE nlohmann_json::nlohmann_json)

add_executable(sim_server server/main.cpp)
target_link_libraries(sim_server PRIVATE sim_core sqlite3_lib enet)

add_executable(sim_client
    client/v2/main.cpp
    client/v2/MainWindow.hpp
    client/v2/MainWindow.cpp
    client/v2/TacticalPlotWidget.hpp
    client/v2/TacticalPlotWidget.cpp
)
target_include_directories(sim_client PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/client/v2)
target_link_libraries(sim_client PRIVATE sim_core enet Qt6::Widgets)

include(CTest)
if(BUILD_TESTING)
    # Database-coupled simulation tests are intentionally not registered
    # until the 2.2 database schema and test fixtures are agreed and built.
    add_executable(test_display_history tests/test_display_history.cpp)
    target_link_libraries(test_display_history PRIVATE sim_core)
    add_test(NAME display_history COMMAND test_display_history)

    add_executable(test_platform_import tests/test_platform_import.cpp)
    target_link_libraries(test_platform_import PRIVATE sim_core sqlite3_lib)
    add_test(NAME platform_import COMMAND test_platform_import)
endif()
