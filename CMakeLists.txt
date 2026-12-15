cmake_minimum_required(VERSION 3.20)
project(harpoon_mp VERSION 2.2 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)

# SQLite is built from the pinned upstream amalgamation so the server and
# typed 2.2 reference-data loader use the same version on macOS and Debian.
FetchContent_Declare(sqlite3 URL https://www.sqlite.org/2024/sqlite-amalgamation-3450200.zip)
FetchContent_Declare(nlohmann_json URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz)
FetchContent_MakeAvailable(nlohmann_json)
FetchContent_MakeAvailable(sqlite3)
add_library(sqlite3_lib STATIC ${sqlite3_SOURCE_DIR}/sqlite3.c)
target_include_directories(sqlite3_lib PUBLIC ${sqlite3_SOURCE_DIR})
find_package(Threads REQUIRED)
target_link_libraries(sqlite3_lib PUBLIC ${CMAKE_DL_LIBS} Threads::Threads)

FetchContent_Declare(enet GIT_REPOSITORY https://github.com/lsalzman/enet.git GIT_TAG v1.3.18)
FetchContent_MakeAvailable(enet)
target_include_directories(enet PUBLIC ${enet_SOURCE_DIR}/include)

find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets)

add_library(sim_core INTERFACE)
target_include_directories(sim_core INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/shared)
target_compile_definitions(sim_core INTERFACE HARPOON_MP_VERSION=\"${PROJECT_VERSION}\")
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
set_target_properties(sim_client PROPERTIES AUTOMOC ON)
target_include_directories(sim_client PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/client/v2)
target_link_libraries(sim_client PRIVATE sim_core enet Qt6::Widgets)

include(CTest)
if(BUILD_TESTING)
    # The legacy simulation/database tests still target the 2.1 schema.
    # Replace and register them after the 2.2 scenario loader and fixtures exist.
    add_executable(test_display_history tests/test_display_history.cpp)
    target_link_libraries(test_display_history PRIVATE sim_core)
    add_test(NAME display_history COMMAND test_display_history)

    add_executable(test_platform_import tests/test_platform_import.cpp)
    target_link_libraries(test_platform_import PRIVATE sim_core sqlite3_lib)
    add_test(NAME platform_import COMMAND test_platform_import)

    add_executable(test_reference_database tests/test_reference_database.cpp)
    target_include_directories(test_reference_database PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/shared)
    target_link_libraries(test_reference_database PRIVATE sqlite3_lib)
    target_compile_definitions(test_reference_database PRIVATE HARPOON_SCHEMA_PATH="${CMAKE_CURRENT_SOURCE_DIR}/database/schema.sql")
    add_test(NAME reference_database COMMAND test_reference_database)

    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME scenario_creation
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_scenario_creation.py)

    add_executable(test_scenario_loader tests/test_scenario_loader.cpp)
    target_link_libraries(test_scenario_loader PRIVATE sim_core sqlite3_lib)
    target_compile_definitions(test_scenario_loader PRIVATE
        HARPOON_REFERENCE_SCHEMA_PATH="${CMAKE_CURRENT_SOURCE_DIR}/database/schema.sql"
        HARPOON_SCENARIO_SCHEMA_PATH="${CMAKE_CURRENT_SOURCE_DIR}/database/scenario_schema.sql")
    add_test(NAME scenario_loader COMMAND test_scenario_loader)
endif()
