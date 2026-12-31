cmake_minimum_required(VERSION 3.25)

# Galaxy Eggbert: a C++23 game over SDL3 (window, input, sound) and OpenGL ES 3.0-class graphics.
#
#   git submodule update --init --depth 1
#   cmake --preset linux && cmake --build --preset linux
#
# This file has the settings; the parts are in:
#   cmake/Dependencies.cmake   the libraries in third_party/
#   src/CMakeLists.txt         the game and the libraries it is made of
#   cmake/Assets.cmake         (from src/) the pictures, worlds, models and sounds beside it
#   cmake/Package.cmake        the Linux package
#   tests/CMakeLists.txt       the tests
# docs/handbook/03-build-and-run.md explains every platform.

# --- Version (docs/releasing.md) ------------------------------------------------------------------
# Decided in one place, VERSION.txt: a Semantic Versioning number, "0.1.0", or "0.1.0-rc.1" for a
# pre-release. The numeric part goes to project(VERSION) and the pre-release identifier sits beside
# it; Android's versionName (android/app/build.gradle) and tools/release/make_release.sh read the
# same file. GALAXY_EGGBERT_VERSION_STRING is the one spelling the build uses (the generated
# GalaxyEggbert/Version.hpp, the package's file name).
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION.txt" GALAXY_EGGBERT_VERSION_STRING LIMIT_COUNT 1)
string(STRIP "${GALAXY_EGGBERT_VERSION_STRING}" GALAXY_EGGBERT_VERSION_STRING)
if(NOT GALAXY_EGGBERT_VERSION_STRING MATCHES "^([0-9]+\\.[0-9]+\\.[0-9]+)(-([0-9A-Za-z.-]+))?$")
    message(FATAL_ERROR "VERSION.txt must hold a Semantic Versioning number such as 0.1.0 or "
                        "0.1.0-rc.1, not \"${GALAXY_EGGBERT_VERSION_STRING}\"")
endif()
set(_ge_version_numeric "${CMAKE_MATCH_1}")
set(GALAXY_EGGBERT_VERSION_PRERELEASE "${CMAKE_MATCH_3}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION.txt")

project(GalaxyEggbert VERSION ${_ge_version_numeric} LANGUAGES C CXX)

set(GALAXY_EGGBERT_GENERATED_INCLUDE_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated/include")
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/cmake/templates/Version.hpp.in"
               "${GALAXY_EGGBERT_GENERATED_INCLUDE_DIR}/GalaxyEggbert/Version.hpp" @ONLY)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Release, Debug or RelWithDebInfo" FORCE)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(EMSCRIPTEN)
    # The browsers' own exceptions, for the libraries too. (Without a flag a throw ends the game.)
    add_compile_options(-fwasm-exceptions)
    add_link_options(-fwasm-exceptions)
    # A computer's program has 8 MB of stack; here it would be 64 kB. The memory grows as needed.
    add_link_options(-sSTACK_SIZE=4MB -sALLOW_MEMORY_GROWTH=1)
endif()

if(MINGW)
    # The programs need no DLL of the compiler beside them.
    add_link_options(-static)
endif()

include(CTest) # the option BUILD_TESTING

# --- Options --------------------------------------------------------------------------------------
option(GALAXY_EGGBERT_ENABLE_CHEATS "Typed cheats and the hidden cheat menu" ON)
option(GALAXY_EGGBERT_SYSTEM_SDL "Use the system's SDL3 and SDL3_mixer instead of third_party/" OFF)
option(GALAXY_EGGBERT_SANITIZE "AddressSanitizer and UndefinedBehaviorSanitizer (GCC, Clang)" OFF)

# Which OpenGL the game asks for first. The game itself draws the same way with each of them, and a
# native build tries the other one when the computer does not have this one (Platform/Window.cpp);
# GALAXY_GRAPHICS=gles3 or gl33 in the environment chooses at run time.
if(EMSCRIPTEN)
    set(_ge_graphics_choices WEBGL2)
elseif(ANDROID)
    set(_ge_graphics_choices GLES3)
elseif(WIN32)
    set(_ge_graphics_choices GL33 GLES3) # Windows drivers seldom offer OpenGL ES themselves
else()
    set(_ge_graphics_choices GLES3 GL33)
endif()
list(GET _ge_graphics_choices 0 _ge_graphics_default)
set(GALAXY_EGGBERT_GRAPHICS "${_ge_graphics_default}" CACHE STRING
    "GLES3 (OpenGL ES 3.0), GL33 (desktop OpenGL 3.3 core) or WEBGL2 (the web)")
set_property(CACHE GALAXY_EGGBERT_GRAPHICS PROPERTY STRINGS ${_ge_graphics_choices})
if(NOT GALAXY_EGGBERT_GRAPHICS IN_LIST _ge_graphics_choices)
    list(JOIN _ge_graphics_choices " or " _ge_graphics_choices)
    message(FATAL_ERROR "GALAXY_EGGBERT_GRAPHICS=${GALAXY_EGGBERT_GRAPHICS} is not possible for "
                        "${CMAKE_SYSTEM_NAME}: use ${_ge_graphics_choices}.")
endif()

message(STATUS "Galaxy Eggbert ${GALAXY_EGGBERT_VERSION_STRING} for ${CMAKE_SYSTEM_NAME}, "
               "${GALAXY_EGGBERT_GRAPHICS}, ${CMAKE_BUILD_TYPE}, "
               "${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")

# --- Everything else ------------------------------------------------------------------------------
include(cmake/Dependencies.cmake)
include(cmake/BuildStamp.cmake)
add_subdirectory(src)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    include(cmake/Package.cmake)
endif()

if(NOT ANDROID)
    add_subdirectory(tests)
endif()

find_package(Doxygen QUIET)
if(DOXYGEN_FOUND)
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/Doxyfile" "${CMAKE_CURRENT_BINARY_DIR}/Doxyfile" @ONLY)
    add_custom_target(GalaxyEggbertDocs
        COMMAND ${DOXYGEN_EXECUTABLE} "${CMAKE_CURRENT_BINARY_DIR}/Doxyfile"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
        COMMENT "Generating API documentation with Doxygen"
        VERBATIM)
endif()
