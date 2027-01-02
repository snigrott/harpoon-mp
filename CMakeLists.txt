cmake_minimum_required(VERSION 3.20)
project(harpoon_mp VERSION 2.7 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Dedicated servers need neither Qt nor the desktop media libraries.
option(HARPOON_BUILD_CLIENT "Build the Qt desktop client and editors" ON)

# Reuses what was compiled before from the same source, also in a new build folder. Used when installed.
option(HARPOON_CCACHE "Compile through ccache when it is installed" ON)
if(HARPOON_CCACHE AND NOT CMAKE_CXX_COMPILER_LAUNCHER AND NOT MSVC)
    find_program(HARPOON_CCACHE_PROGRAM ccache)
    if(HARPOON_CCACHE_PROGRAM)
        set(CMAKE_C_COMPILER_LAUNCHER "${HARPOON_CCACHE_PROGRAM}")
        set(CMAKE_CXX_COMPILER_LAUNCHER "${HARPOON_CCACHE_PROGRAM}")
    endif()
endif()

# The dev build. GCC's -Og costs little time to compile, and the tests run about eight times
# faster than without it. Clang has no such middle: its -Og takes minutes for the large tests.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    add_compile_options($<$<CONFIG:Debug>:-Og>)
endif()

include(cmake/WindowsSupport.cmake)
include(FetchContent)

# Libraries come as archives of one commit: about 9 MB. Cloning them with git downloads their whole
# history, over 300 MB. A commit cannot be moved like a tag.
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

FetchContent_Declare(nlohmann_json URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
    URL_HASH SHA256=d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d)
set(JSON_SystemInclude ON CACHE INTERNAL "") # Its own warnings are not ours to fix.
FetchContent_MakeAvailable(nlohmann_json)

# ENet after v1.3.18 (that one stops receiving after losses), pinned by commit because tags can be moved.
FetchContent_Declare(enet URL https://github.com/lsalzman/enet/archive/5a9c537fd464b3c6d3c55e1d3bd47588faf71b42.tar.gz)
FetchContent_MakeAvailable(enet)
target_include_directories(enet PUBLIC ${enet_SOURCE_DIR}/include)
harpoon_configure_enet()

find_package(Threads REQUIRED)
if(HARPOON_BUILD_CLIENT)
find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets)

# GR-077: miniaudio plays the battle sounds with the system's own audio; nothing else to install.
# One source file of ours compiles it, so its own build files are not used.
FetchContent_Declare(miniaudio URL https://github.com/mackron/miniaudio/archive/9634bedb5b5a2ca38c1ee7108a9358a4e233f14d.tar.gz SOURCE_SUBDIR no-build)
FetchContent_MakeAvailable(miniaudio)
# GR-077: contact pictures in WebP. Only the decoder, compiled in, so that no Qt plugin is needed.
foreach(extra ANIM_UTILS CWEBP DWEBP GIF2WEBP IMG2WEBP VWEBP WEBPINFO LIBWEBPMUX WEBPMUX EXTRAS)
    set(WEBP_BUILD_${extra} OFF CACHE BOOL "" FORCE)
endforeach()
# "no-build" does not exist in it on purpose: this only downloads it, and add_subdirectory below adds it.
FetchContent_Declare(libwebp URL https://github.com/webmproject/libwebp/archive/4fa21912338357f89e4fd51cf2368325b59e9bd9.tar.gz SOURCE_SUBDIR no-build)
FetchContent_MakeAvailable(libwebp)
add_subdirectory(${libwebp_SOURCE_DIR} ${libwebp_BINARY_DIR} EXCLUDE_FROM_ALL) # Nothing of it is installed or built unused.

add_library(harpoon_audio STATIC client/v2/AudioPlayer.cpp)
target_include_directories(harpoon_audio PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/client/v2 PRIVATE ${miniaudio_SOURCE_DIR})
target_link_libraries(harpoon_audio PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
if(UNIX AND NOT APPLE)
    target_link_libraries(harpoon_audio PRIVATE m)
endif()
endif() # HARPOON_BUILD_CLIENT

# The game, compiled once for the server, the tools and every test: one file for each part (AGENTS.md).
add_library(sim_core STATIC
    shared/sim/turn.cpp
    shared/sim/setup.cpp
    shared/sim/orders.cpp
    shared/sim/victory.cpp
    shared/sim/seekers.cpp
    shared/sim/strikes.cpp
    shared/sim/bombs.cpp
    shared/sim/jamming.cpp
    shared/sim/movement.cpp
    shared/sim/flight.cpp
    shared/sim/civil_flights.cpp
    shared/sim/hailing.cpp
    shared/sim/air_combat.cpp
    shared/sim/unmanned.cpp
    shared/sim/detection.cpp
    shared/sensors/radar.cpp
    shared/sensors/esm.cpp
    shared/sensors/sonar.cpp
    shared/sensors/visual.cpp
    shared/sensors/transponder.cpp
    shared/sensors/magnetic.cpp
    shared/sensors/infrared.cpp
    shared/sensors/sonobuoys.cpp
    shared/sim/mines.cpp
    shared/sim/minesweeping.cpp
    shared/sim/special_mines.cpp
    shared/doctrine/commander.cpp
    shared/doctrine/captain.cpp
    shared/doctrine/air.cpp
    shared/doctrine/air_support.cpp
    shared/doctrine/bases.cpp
    shared/doctrine/dogfight.cpp
    shared/doctrine/survive.cpp
    shared/doctrine/fight.cpp
    shared/doctrine/identify.cpp
    shared/doctrine/investigate.cpp
    shared/doctrine/mission.cpp
    shared/doctrine/blend.cpp
    shared/doctrine/mines.cpp
    shared/sim/skippers.cpp
    shared/sim/contacts.cpp
    shared/sim/comms.cpp
    shared/sim/tactics.cpp
    shared/sim/launch.cpp
    shared/sim/missiles.cpp
    shared/sim/torpedoes.cpp
    shared/sim/gunnery.cpp
    shared/sim/close_defence.cpp
    shared/sim/damage.cpp
    shared/sim/snapshot.cpp
)
if(NOT MSVC) # The tests play whole battles: too slow without any optimization.
    target_compile_options(sim_core PRIVATE $<$<CONFIG:Debug>:-Og>)
endif()
target_include_directories(sim_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/shared)
# Where maps, database and scenarios are when they are not in the current folder. An
# installed copy uses "." because the source folder exists only on the build machine.
set(HARPOON_DATA_DIR "${CMAKE_CURRENT_SOURCE_DIR}" CACHE STRING "Folder of the game data")
target_compile_definitions(sim_core PUBLIC
    HARPOON_SOURCE_DIR=\"${HARPOON_DATA_DIR}\"
)
target_link_libraries(sim_core PUBLIC nlohmann_json::nlohmann_json)

# The release number is stated once, in project() above. The commit is added at build time, in a small
# file of its own: a new commit must not compile the large files again that show it.
set(HARPOON_GENERATED "${CMAKE_CURRENT_BINARY_DIR}/generated")
configure_file(cmake/harpoon_version.hpp.in "${HARPOON_GENERATED}/harpoon_version.hpp" @ONLY)
add_custom_target(harpoon_commit
    COMMAND "${CMAKE_COMMAND}" "-DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
        "-DOUTPUT=${HARPOON_GENERATED}/harpoon_commit.cpp" -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/WriteVersion.cmake"
    BYPRODUCTS "${HARPOON_GENERATED}/harpoon_commit.cpp"
    VERBATIM)
add_library(harpoon_version STATIC "${HARPOON_GENERATED}/harpoon_commit.cpp")
set_source_files_properties("${HARPOON_GENERATED}/harpoon_commit.cpp" PROPERTIES GENERATED ON)
add_dependencies(harpoon_version harpoon_commit)
target_include_directories(harpoon_version PUBLIC "${HARPOON_GENERATED}")

add_executable(sim_server server/main.cpp)
target_link_libraries(sim_server PRIVATE sim_core enet harpoon_version Threads::Threads)
harpoon_windows_executable(sim_server)
# Keep symbols and frame pointers in the server even in the normal Release
# build so fatal-signal backtraces can be resolved to useful source locations.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    # -g1 has functions and lines, which is all that needs. The rest of -g makes this file, the slowest
    # of all, take two thirds longer to compile.
    target_compile_options(sim_server PRIVATE -g1 -fno-omit-frame-pointer)
elseif(MSVC)
    target_compile_options(sim_server PRIVATE /Zi)
    target_link_options(sim_server PRIVATE /DEBUG /OPT:REF /OPT:ICF)
endif()

if(HARPOON_BUILD_CLIENT)
# The database editor, compiled once for the client, its own program and its test.
add_library(database_editor STATIC client/v2/DatabaseEditor.hpp client/v2/DatabaseEditor.cpp)
set_target_properties(database_editor PROPERTIES AUTOMOC ON)
target_include_directories(database_editor PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/client/v2 ${libwebp_SOURCE_DIR}/src)
target_link_libraries(database_editor PUBLIC sim_core webpdecoder Qt6::Widgets)

add_executable(sim_client
    client/v2/main.cpp
    client/v2/StartWindow.hpp
    client/v2/StartWindow.cpp
    client/v2/ServerManager.cpp
    client/v2/ServerManager.hpp
    client/v2/LocalServer.hpp
    client/v2/LocalServer.cpp
    client/v2/Theme.hpp
    client/v2/PanelSection.hpp
    client/v2/MainWindow.hpp
    client/v2/PlayView.hpp
    client/v2/LaneMenu.hpp
    client/v2/MainWindow.cpp
    client/v2/ClassicSymbols.hpp
    client/v2/ClassicView.hpp
    client/v2/ClassicView.cpp
    client/v2/TimeButtons.hpp
    client/v2/GroupOrders.hpp
    client/v2/Formation.hpp
    client/v2/FormationEditor.hpp
    client/v2/FormationEditor.cpp
    client/v2/StaffPicture.hpp
    client/v2/StaffMessagePanel.hpp
    client/v2/StaffMessagePanel.cpp
    client/v2/PlayersPanel.hpp
    client/v2/PlayersPanel.cpp
    client/v2/TacticalPlotWidget.hpp
    client/v2/TacticalPlotWidget.cpp
    client/v2/GeographicMapLayer.hpp
    client/v2/GeographicMapLayer.cpp
    client/v2/SeaUseLayer.hpp
    client/v2/AirRouteLayer.hpp
    client/v2/SeaUseLayer.cpp
    client/v2/AirRouteLayer.cpp
    client/v2/ReferenceMapLayer.hpp
    client/v2/ReferenceMapLayer.cpp
    client/v2/CellField.hpp
    client/v2/ElevationMapLayer.hpp
    client/v2/ElevationMapLayer.cpp
    client/v2/BathymetryMapLayer.hpp
    client/v2/BathymetryMapLayer.cpp
    client/v2/OrderPanels.hpp
    client/v2/AirOperationsWindow.hpp
    client/v2/RouteEditor.hpp
    client/v2/DoctrineEditor.hpp
    client/v2/DoctrineEditor.cpp
    client/v2/OrdersWindow.hpp
    client/v2/OrdersWindow.cpp
    client/v2/ScenarioList.hpp
    client/v2/ScenarioLoader.hpp
    client/v2/ScenarioLoader.cpp
    client/v2/ScenarioEditor.hpp
    client/v2/ScenarioEditor.cpp
    client/v2/UnitPalette.hpp
    client/v2/UnitPalette.cpp
)
# The database editor as a program of its own; the client opens the same window.
add_executable(harpoon_database client/v2/database_editor_main.cpp)
target_link_libraries(harpoon_database PRIVATE database_editor)
set_target_properties(sim_client PROPERTIES AUTOMOC ON)
target_include_directories(sim_client PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/client/v2)
target_link_libraries(sim_client PRIVATE sim_core enet Qt6::Widgets)
target_link_libraries(sim_client PRIVATE harpoon_audio database_editor)
target_link_libraries(sim_client PRIVATE harpoon_version)
harpoon_windows_executable(sim_client harpoon_database)
harpoon_deploy_qt(sim_client)
harpoon_deploy_qt(harpoon_database)
endif() # HARPOON_BUILD_CLIENT

include(CTest)
if(BUILD_TESTING)
    add_executable(test_network_state tests/test_network_state.cpp)
    target_link_libraries(test_network_state PRIVATE sim_core)
    target_compile_definitions(test_network_state PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_definitions(test_network_state PRIVATE HARPOON_TEST_DATABASE=\"${CMAKE_CURRENT_SOURCE_DIR}/tests/scenarios/norwegian_sea_large.json\")
    add_test(NAME network_state COMMAND test_network_state)

    add_executable(test_units tests/test_units.cpp)
    target_link_libraries(test_units PRIVATE sim_core)
    add_test(NAME units COMMAND test_units)

    add_executable(test_core tests/test_core.cpp)
    target_link_libraries(test_core PRIVATE sim_core)
    target_compile_definitions(test_core PRIVATE HARPOON_TEST_DATABASE=\"${CMAKE_CURRENT_SOURCE_DIR}/tests/scenarios/norwegian_sea_large.json\")
    add_test(NAME core COMMAND test_core)

    if(HARPOON_BUILD_CLIENT)
    add_executable(test_display_history tests/test_display_history.cpp)
    target_link_libraries(test_display_history PRIVATE sim_core)
    add_test(NAME display_history COMMAND test_display_history)

    add_executable(test_map_palette tests/test_map_palette.cpp)
    target_link_libraries(test_map_palette PRIVATE sim_core)
    target_compile_definitions(test_map_palette PRIVATE HARPOON_TEST_PALETTE=\"${CMAKE_CURRENT_SOURCE_DIR}/config/map_palette.json\")
    add_test(NAME map_palette COMMAND test_map_palette)

    add_executable(test_geographic_map_layer
        tests/test_geographic_map_layer.cpp
        client/v2/GeographicMapLayer.cpp
        client/v2/ReferenceMapLayer.cpp
        client/v2/ElevationMapLayer.cpp
        client/v2/BathymetryMapLayer.cpp
    )
    target_include_directories(test_geographic_map_layer PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/client/v2)
    target_link_libraries(test_geographic_map_layer PRIVATE sim_core Qt6::Widgets)
    add_test(NAME geographic_map_layer COMMAND test_geographic_map_layer)

    add_executable(test_contact_symbols tests/test_contact_symbols.cpp)
    target_include_directories(test_contact_symbols PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/client/v2)
    target_link_libraries(test_contact_symbols PRIVATE sim_core Qt6::Widgets)
    target_compile_definitions(test_contact_symbols PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME contact_symbols COMMAND test_contact_symbols)

    add_executable(test_map_mouse
        tests/test_map_mouse.cpp
        client/v2/TacticalPlotWidget.hpp
        client/v2/TacticalPlotWidget.cpp
        client/v2/GeographicMapLayer.cpp
        client/v2/ReferenceMapLayer.cpp
        client/v2/SeaUseLayer.cpp
        client/v2/AirRouteLayer.cpp
        client/v2/ElevationMapLayer.cpp
        client/v2/BathymetryMapLayer.cpp
    )
    set_target_properties(test_map_mouse PROPERTIES AUTOMOC ON)
    target_include_directories(test_map_mouse PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/client/v2)
    target_link_libraries(test_map_mouse PRIVATE sim_core Qt6::Widgets)
    add_test(NAME map_mouse COMMAND test_map_mouse)
    add_executable(test_theme tests/test_theme.cpp client/v2/Theme.hpp)
    target_include_directories(test_theme PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/client/v2)
    target_link_libraries(test_theme PRIVATE sim_core Qt6::Widgets)
    add_test(NAME theme COMMAND test_theme)
    if(NOT WIN32) # Windows deployments carry only the normal platform plugin.
        set_tests_properties(contact_symbols geographic_map_layer map_mouse theme PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()

    endif() # HARPOON_BUILD_CLIENT

    # GR-032: the estimated records must match the formulas and facts they came from.
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        if(UNIX)
            add_test(NAME server_modes COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_server_modes.py $<TARGET_FILE:sim_server> ${CMAKE_CURRENT_SOURCE_DIR})
            set_tests_properties(server_modes PROPERTIES TIMEOUT 360)
        endif()
        add_test(NAME turn_mail COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_turn_mail.py)
        add_test(NAME sources COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tools/sources.py --check)
        add_test(NAME aircraft_data_gaps COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tools/aircraft_data_gaps.py --check)
        add_test(NAME estimates COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tools/harpoon_estimates.py check)
    endif()

    add_executable(test_computer tests/test_computer.cpp)
    target_link_libraries(test_computer PRIVATE sim_core)
    target_compile_definitions(test_computer PRIVATE HARPOON_SOURCE_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}\")
    add_test(NAME computer COMMAND test_computer)
    add_test(NAME computer_battle COMMAND test_computer battle)

    add_executable(test_fire_control tests/test_fire_control.cpp)
    target_link_libraries(test_fire_control PRIVATE sim_core)
    target_compile_definitions(test_fire_control PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME fire_control COMMAND test_fire_control)

    add_executable(test_uncertainty tests/test_uncertainty.cpp)
    target_link_libraries(test_uncertainty PRIVATE sim_core)
    target_compile_definitions(test_uncertainty PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME uncertainty COMMAND test_uncertainty)

    add_executable(test_comms tests/test_comms.cpp)
    target_link_libraries(test_comms PRIVATE sim_core)
    target_compile_definitions(test_comms PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME comms COMMAND test_comms)

    add_executable(test_close_defence tests/test_close_defence.cpp)
    target_link_libraries(test_close_defence PRIVATE sim_core)
    target_compile_definitions(test_close_defence PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME close_defence COMMAND test_close_defence)

    add_executable(test_armor tests/test_armor.cpp)
    target_link_libraries(test_armor PRIVATE sim_core)
    target_compile_definitions(test_armor PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME armor COMMAND test_armor)

    add_executable(test_gunnery tests/test_gunnery.cpp)
    target_link_libraries(test_gunnery PRIVATE sim_core)
    target_compile_definitions(test_gunnery PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME gunnery COMMAND test_gunnery)

    add_executable(test_repeatable tests/test_repeatable.cpp)
    target_link_libraries(test_repeatable PRIVATE sim_core)
    target_compile_definitions(test_repeatable PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME repeatable COMMAND test_repeatable)

    add_executable(test_weapon_guidance tests/test_weapon_guidance.cpp)
    target_link_libraries(test_weapon_guidance PRIVATE sim_core)
    target_compile_definitions(test_weapon_guidance PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME weapon_guidance COMMAND test_weapon_guidance)

    add_executable(test_network_play tests/test_network_play.cpp)
    target_link_libraries(test_network_play PRIVATE sim_core enet)
    target_compile_definitions(test_network_play PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME network_play COMMAND test_network_play)

    add_executable(test_game_journal tests/test_game_journal.cpp)
    target_link_libraries(test_game_journal PRIVATE sim_core)
    target_compile_definitions(test_game_journal PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME game_journal COMMAND test_game_journal)

    add_executable(test_connection tests/test_connection.cpp)
    target_include_directories(test_connection PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/shared)
    target_link_libraries(test_connection PRIVATE enet)
    add_test(NAME connection COMMAND test_connection)

    add_executable(test_torpedo_attacks tests/test_torpedo_attacks.cpp)
    target_link_libraries(test_torpedo_attacks PRIVATE sim_core)
    target_compile_definitions(test_torpedo_attacks PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME torpedo_attacks COMMAND test_torpedo_attacks)

    add_executable(test_torpedo_wires tests/test_torpedo_wires.cpp)
    target_link_libraries(test_torpedo_wires PRIVATE sim_core)
    target_compile_definitions(test_torpedo_wires PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME torpedo_wires COMMAND test_torpedo_wires)

    add_executable(test_weapon_limits tests/test_weapon_limits.cpp)
    target_link_libraries(test_weapon_limits PRIVATE sim_core)
    target_compile_definitions(test_weapon_limits PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME weapon_limits COMMAND test_weapon_limits)

    add_executable(test_air_combat tests/test_air_combat.cpp)
    target_link_libraries(test_air_combat PRIVATE sim_core)
    target_compile_definitions(test_air_combat PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME air_combat COMMAND test_air_combat)

    add_executable(test_dogfight tests/test_dogfight.cpp)
    target_link_libraries(test_dogfight PRIVATE sim_core)
    target_compile_definitions(test_dogfight PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME dogfight COMMAND test_dogfight)

    add_executable(test_detectors tests/test_detectors.cpp)
    target_link_libraries(test_detectors PRIVATE sim_core)
    target_compile_definitions(test_detectors PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME detectors COMMAND test_detectors)

    add_executable(test_sonobuoys tests/test_sonobuoys.cpp)
    target_link_libraries(test_sonobuoys PRIVATE sim_core)
    target_compile_definitions(test_sonobuoys PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME sonobuoys COMMAND test_sonobuoys)

    add_executable(test_mines tests/test_mines.cpp)
    target_link_libraries(test_mines PRIVATE sim_core)
    target_compile_definitions(test_mines PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME mines COMMAND test_mines)

    add_executable(test_minesweeping tests/test_minesweeping.cpp)
    target_link_libraries(test_minesweeping PRIVATE sim_core)
    target_compile_definitions(test_minesweeping PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME minesweeping COMMAND test_minesweeping)

    add_executable(test_special_mines tests/test_special_mines.cpp)
    target_link_libraries(test_special_mines PRIVATE sim_core)
    target_compile_definitions(test_special_mines PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME special_mines COMMAND test_special_mines)

    add_executable(test_training tests/test_training.cpp)
    target_link_libraries(test_training PRIVATE sim_core)
    target_compile_definitions(test_training PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME training COMMAND test_training)
    add_executable(test_hailing tests/test_hailing.cpp)
    target_link_libraries(test_hailing PRIVATE sim_core)
    target_compile_definitions(test_hailing PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME hailing COMMAND test_hailing)
    add_executable(test_play_styles tests/test_play_styles.cpp)
    target_link_libraries(test_play_styles PRIVATE sim_core)
    target_compile_definitions(test_play_styles PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME play_styles COMMAND test_play_styles)
    add_executable(test_civilians tests/test_civilians.cpp)
    target_link_libraries(test_civilians PRIVATE sim_core)
    target_compile_definitions(test_civilians PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME civilians COMMAND test_civilians)
    add_executable(test_investigate tests/test_investigate.cpp)
    target_link_libraries(test_investigate PRIVATE sim_core)
    target_compile_definitions(test_investigate PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME investigate COMMAND test_investigate)
    add_executable(test_air_defence tests/test_air_defence.cpp)
    target_link_libraries(test_air_defence PRIVATE sim_core)
    target_compile_definitions(test_air_defence PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME air_defence COMMAND test_air_defence)
    add_executable(test_land_sight tests/test_land_sight.cpp)
    target_link_libraries(test_land_sight PRIVATE sim_core)
    target_compile_definitions(test_land_sight PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME land_sight COMMAND test_land_sight)
    add_executable(test_geo tests/test_geo.cpp)
    target_link_libraries(test_geo PRIVATE sim_core)
    target_compile_definitions(test_geo PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME geo COMMAND test_geo)

    add_executable(test_torpedo_tubes tests/test_torpedo_tubes.cpp)
    target_link_libraries(test_torpedo_tubes PRIVATE sim_core)
    target_compile_definitions(test_torpedo_tubes PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME torpedo_tubes COMMAND test_torpedo_tubes)
    add_executable(test_seekers tests/test_seekers.cpp)
    target_link_libraries(test_seekers PRIVATE sim_core)
    target_compile_definitions(test_seekers PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME seekers COMMAND test_seekers)
    add_executable(test_strikes tests/test_strikes.cpp)
    target_link_libraries(test_strikes PRIVATE sim_core)
    target_compile_definitions(test_strikes PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME strikes COMMAND test_strikes)
    add_executable(test_air_war tests/test_air_war.cpp)
    target_link_libraries(test_air_war PRIVATE sim_core)
    target_compile_definitions(test_air_war PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME air_war COMMAND test_air_war)
    add_executable(test_jamming tests/test_jamming.cpp)
    target_link_libraries(test_jamming PRIVATE sim_core)
    target_compile_definitions(test_jamming PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME jamming COMMAND test_jamming)
    add_executable(test_victory tests/test_victory.cpp)
    target_link_libraries(test_victory PRIVATE sim_core)
    target_compile_definitions(test_victory PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME victory COMMAND test_victory)
    add_executable(test_naming tests/test_naming.cpp)
    target_link_libraries(test_naming PRIVATE sim_core)
    target_compile_definitions(test_naming PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME group_names COMMAND test_naming)

    add_executable(test_air_traffic tests/test_air_traffic.cpp)
    target_link_libraries(test_air_traffic PRIVATE sim_core)
    target_compile_definitions(test_air_traffic PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME air_traffic COMMAND test_air_traffic)

    add_executable(test_fire_reports tests/test_fire_reports.cpp)
    target_link_libraries(test_fire_reports PRIVATE sim_core)
    target_compile_definitions(test_fire_reports PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME fire_reports COMMAND test_fire_reports)

    add_executable(test_torpedo_wake tests/test_torpedo_wake.cpp)
    target_link_libraries(test_torpedo_wake PRIVATE sim_core)
    target_compile_definitions(test_torpedo_wake PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME torpedo_wake COMMAND test_torpedo_wake)

    add_executable(test_surface_tactics tests/test_surface_tactics.cpp)
    target_link_libraries(test_surface_tactics PRIVATE sim_core)
    target_compile_definitions(test_surface_tactics PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME surface_tactics COMMAND test_surface_tactics)

    add_executable(test_straight_torpedoes tests/test_straight_torpedoes.cpp)
    target_link_libraries(test_straight_torpedoes PRIVATE sim_core)
    target_compile_definitions(test_straight_torpedoes PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME straight_torpedoes COMMAND test_straight_torpedoes)

    add_executable(test_decision_windows tests/test_decision_windows.cpp)
    target_link_libraries(test_decision_windows PRIVATE sim_core)
    target_compile_definitions(test_decision_windows PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME decision_windows COMMAND test_decision_windows)

    add_executable(test_turn_report tests/test_turn_report.cpp)
    target_link_libraries(test_turn_report PRIVATE sim_core)
    target_compile_definitions(test_turn_report PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME turn_report COMMAND test_turn_report)

    add_executable(test_order_log tests/test_order_log.cpp)
    target_link_libraries(test_order_log PRIVATE sim_core)
    target_compile_definitions(test_order_log PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME order_log COMMAND test_order_log)

    # Several battles from start to finish (#16), each a test of its own so that they run side by side.
    add_executable(test_full_sequence tests/test_full_sequence.cpp)
    target_link_libraries(test_full_sequence PRIVATE sim_core)
    target_compile_definitions(test_full_sequence PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    foreach(battle tutorial_3_helicopters russia_china convoy two_carriers denmark_strait_1941 guadalcanal_1942 guadalcanal_first_night_1942 norwegian_sea_shipping strike_on_andoya_1989)
        add_test(NAME full_sequence_${battle} COMMAND test_full_sequence ${battle})
    endforeach()

    add_executable(test_air_operations tests/test_air_operations.cpp)
    target_link_libraries(test_air_operations PRIVATE sim_core)
    target_compile_definitions(test_air_operations PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME air_operations COMMAND test_air_operations)

    add_executable(test_scenario_tools tests/test_scenario_tools.cpp)
    target_link_libraries(test_scenario_tools PRIVATE sim_core)
    add_test(NAME scenario_tools COMMAND test_scenario_tools)

    add_executable(test_lanes tests/test_lanes.cpp)
    target_link_libraries(test_lanes PRIVATE sim_core)
    add_test(NAME lanes COMMAND test_lanes)
    add_test(NAME lanes_voyages COMMAND test_lanes voyages)

    add_executable(test_database_catalog tests/test_database_catalog.cpp)
    target_link_libraries(test_database_catalog PRIVATE sim_core)
    target_compile_definitions(test_database_catalog PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME database_catalog COMMAND test_database_catalog)
    if(HARPOON_BUILD_CLIENT)
    add_executable(test_database_editor tests/test_database_editor.cpp)
    target_link_libraries(test_database_editor PRIVATE database_editor)
    target_compile_definitions(test_database_editor PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME database_editor COMMAND test_database_editor)
    if(NOT WIN32)
        set_tests_properties(database_editor PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()

    endif() # HARPOON_BUILD_CLIENT

    add_executable(test_start_game tests/test_start_game.cpp)
    target_link_libraries(test_start_game PRIVATE sim_core)
    add_test(NAME start_game COMMAND test_start_game)

    add_executable(test_server_config tests/test_server_config.cpp)
    target_include_directories(test_server_config PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/shared)
    target_link_libraries(test_server_config PRIVATE nlohmann_json::nlohmann_json)
    target_compile_definitions(test_server_config PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME server_config COMMAND test_server_config)
    harpoon_windows_executable(test_server_config)

    add_executable(test_server_startup tests/test_server_startup.cpp)
    target_include_directories(test_server_startup PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/shared)
    target_link_libraries(test_server_startup PRIVATE nlohmann_json::nlohmann_json)
    target_compile_definitions(test_server_startup PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME server_startup COMMAND test_server_startup)
    harpoon_windows_executable(test_server_startup)

    add_executable(test_server_lifecycle tests/test_server_lifecycle.cpp)
    target_include_directories(test_server_lifecycle PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/shared)
    target_link_libraries(test_server_lifecycle PRIVATE nlohmann_json::nlohmann_json)
    add_test(NAME server_lifecycle COMMAND test_server_lifecycle)
    harpoon_windows_executable(test_server_lifecycle)

    add_executable(test_server_console tests/test_server_console.cpp)
    target_include_directories(test_server_console PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/shared)
    target_link_libraries(test_server_console PRIVATE nlohmann_json::nlohmann_json)
    target_compile_definitions(test_server_console PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME server_console COMMAND test_server_console)
    harpoon_windows_executable(test_server_console)

    if(HARPOON_BUILD_CLIENT)
    add_executable(test_play_view tests/test_play_view.cpp client/v2/PlayView.hpp)
    target_include_directories(test_play_view PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/client/v2)
    target_link_libraries(test_play_view PRIVATE Qt6::Core)
    add_test(NAME play_view COMMAND test_play_view)

    # Runs itself as the server, so that no network port is needed.
    add_executable(test_local_server tests/test_local_server.cpp client/v2/LocalServer.hpp client/v2/LocalServer.cpp)
    set_target_properties(test_local_server PROPERTIES AUTOMOC ON)
    target_include_directories(test_local_server PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/client/v2)
    target_link_libraries(test_local_server PRIVATE sim_core Qt6::Core)
    add_test(NAME local_server COMMAND test_local_server)

    endif() # HARPOON_BUILD_CLIENT

    add_executable(test_platform_import tests/test_platform_import.cpp)
    target_link_libraries(test_platform_import PRIVATE sim_core)
    add_test(NAME platform_import COMMAND test_platform_import)

    if(HARPOON_BUILD_CLIENT)
    add_executable(test_staff_picture tests/test_staff_picture.cpp)
    target_include_directories(test_staff_picture PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/client/v2)
    target_link_libraries(test_staff_picture PRIVATE sim_core)
    add_test(NAME staff_picture COMMAND test_staff_picture)
    add_executable(test_group_orders tests/test_group_orders.cpp)
    target_include_directories(test_group_orders PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/client/v2)
    target_link_libraries(test_group_orders PRIVATE sim_core)
    add_test(NAME group_orders COMMAND test_group_orders)

    add_executable(test_media_cues tests/test_media_cues.cpp)
    target_include_directories(test_media_cues PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/client/v2)
    target_link_libraries(test_media_cues PRIVATE sim_core)
    target_compile_definitions(test_media_cues PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME media_cues COMMAND test_media_cues)

    add_executable(test_audio_player tests/test_audio_player.cpp)
    target_link_libraries(test_audio_player PRIVATE harpoon_audio sim_core)
    target_include_directories(test_audio_player PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/client/v2)
    target_compile_definitions(test_audio_player PRIVATE HARPOON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME audio_player COMMAND test_audio_player)

    add_executable(test_picture_file tests/test_picture_file.cpp)
    target_include_directories(test_picture_file PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/client/v2 ${libwebp_SOURCE_DIR}/src)
    target_link_libraries(test_picture_file PRIVATE webpdecoder Qt6::Gui)
    add_test(NAME picture_file COMMAND test_picture_file)

    harpoon_windows_executable(test_staff_picture test_group_orders test_media_cues test_audio_player test_picture_file test_display_history
        test_map_palette test_geographic_map_layer test_contact_symbols test_map_mouse test_theme test_play_view test_local_server test_database_editor)
    endif() # HARPOON_BUILD_CLIENT

    harpoon_windows_executable(test_connection test_network_state test_units test_core
        test_platform_import test_computer test_scenario_tools test_lanes test_air_operations test_start_game test_database_catalog)

    # Whole battles and voyages of many hours. The dev preset leaves them out (CMakePresets.json); they run at night, and with `ctest -L long`.
    set_tests_properties(computer_battle lanes_voyages full_sequence_convoy full_sequence_guadalcanal_1942
        full_sequence_guadalcanal_first_night_1942 full_sequence_norwegian_sea_shipping PROPERTIES LABELS long)
    # GitHub builds and tests the client beside the game (build.yml). A test that needs HARPOON_BUILD_CLIENT belongs in this list.
    if(HARPOON_BUILD_CLIENT)
        set(client_tests display_history map_palette geographic_map_layer contact_symbols map_mouse theme database_editor
            play_view local_server staff_picture group_orders media_cues audio_player picture_file)
        set_tests_properties(${client_tests} PROPERTIES LABELS client)
        list(TRANSFORM client_tests PREPEND test_ OUTPUT_VARIABLE client_test_programs)
        add_custom_target(client_checks DEPENDS sim_client harpoon_database ${client_test_programs})
    endif()

    # What a player made must not decide whether the game's tests pass.
    get_property(all_tests DIRECTORY PROPERTY TESTS)
    set_property(TEST ${all_tests} APPEND PROPERTY ENVIRONMENT "HARPOON_PLAYER_FOLDER=${CMAKE_CURRENT_BINARY_DIR}/no-player")
endif()
