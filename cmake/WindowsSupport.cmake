# Windows settings of the build.
# Everything here is a no-op on other platforms.
set(HARPOON_WINDOWS_SUPPORT_DIR ${CMAKE_CURRENT_LIST_DIR})

if(WIN32)
    # windows.h (reached through ENet) otherwise defines min() and max() macros.
    add_compile_definitions(NOMINMAX _CRT_SECURE_NO_WARNINGS)
    # The larger stack matches Linux and macOS (8 MiB); Windows defaults to 1 MiB.
    if(MSVC)
        # Sources are UTF-8 without a BOM. The simulation is header-only, so its
        # object files exceed the default COFF section limit.
        add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/utf-8> $<$<COMPILE_LANGUAGE:CXX>:/bigobj>)
        add_link_options(/STACK:8388608)
        # Without this, Visual Studio compiles the files of one program one after the other.
        add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:/MP>)
    else()
        add_link_options(-Wl,--stack,8388608)
    endif()

    # Visual Studio would otherwise use build/Release/. Keep programs directly in
    # the build directory, where the documented commands and data lookup expect them.
    # The $<0:> stops CMake from appending a per-configuration folder.
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<0:>")
endif()

# ENet's own CMake file links its Windows system libraries only for MinGW.
function(harpoon_configure_enet)
    if(WIN32)
        target_link_libraries(enet ws2_32 winmm)
    endif()
endfunction()

function(harpoon_windows_executable)
    if(NOT WIN32)
        return()
    endif()
    foreach(target IN LISTS ARGN)
        if(MSVC)
            target_sources(${target} PRIVATE ${HARPOON_WINDOWS_SUPPORT_DIR}/harpoon.manifest)
        else()
            target_sources(${target} PRIVATE ${HARPOON_WINDOWS_SUPPORT_DIR}/harpoon_manifest.rc)
        endif()
    endforeach()
endfunction()

# Copy the Qt DLLs and platform plugin beside the client so that it starts
# without Qt on PATH.
function(harpoon_deploy_qt target)
    if(NOT WIN32 OR CMAKE_CROSSCOMPILING)
        return()
    endif()
    get_target_property(qmake Qt6::qmake IMPORTED_LOCATION)
    get_filename_component(qt_bin "${qmake}" DIRECTORY)
    find_program(HARPOON_WINDEPLOYQT NAMES windeployqt6 windeployqt HINTS "${qt_bin}")
    if(NOT HARPOON_WINDEPLOYQT)
        message(WARNING "windeployqt not found; add Qt's bin folder to PATH to run ${target}.")
        return()
    endif()
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND "${HARPOON_WINDEPLOYQT}" --verbose 0 --no-translations --no-compiler-runtime
                "$<TARGET_FILE:${target}>"
        COMMENT "Copying the Qt runtime beside ${target}"
        VERBATIM)
endfunction()
