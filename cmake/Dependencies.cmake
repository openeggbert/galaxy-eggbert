# The libraries the game is built with, all of them Git submodules pinned to a release
# (docs/provenance/third-party.md has their versions and licences):
#
#   third_party/meta-gl     meta-gl::meta-gl          the OpenGL functions, loaded and typed
#   third_party/SDL         SDL3::SDL3                window, input, files, sound device
#   third_party/SDL_mixer   SDL3_mixer::SDL3_mixer    decoding and mixing the sounds and the music
#   third_party/enet        enet                      the network game's connections (not on the web)
#   third_party/curl        CURL::libcurl             games through a server (Linux and Windows)
#   third_party/mbedtls     mbedtls                   curl's encryption on Linux, with third_party/tf-psa-crypto

# Where games through a server can be played.
if(WIN32 OR (UNIX AND NOT (ANDROID OR APPLE OR EMSCRIPTEN)))
    set(GALAXY_EGGBERT_SERVER_GAMES ON)
else()
    set(GALAXY_EGGBERT_SERVER_GAMES OFF)
endif()

set(_ge_submodules meta-gl)
if(NOT EMSCRIPTEN)
    list(APPEND _ge_submodules enet)
endif()
if(GALAXY_EGGBERT_SERVER_GAMES)
    list(APPEND _ge_submodules curl)
    if(NOT WIN32)
        list(APPEND _ge_submodules mbedtls tf-psa-crypto)
    endif()
endif()
if(NOT GALAXY_EGGBERT_SYSTEM_SDL)
    list(APPEND _ge_submodules SDL SDL_mixer)
endif()
foreach(_ge_submodule IN LISTS _ge_submodules)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/${_ge_submodule}/CMakeLists.txt")
        message(FATAL_ERROR "third_party/${_ge_submodule} is empty. Fetch the submodules first:\n"
                            "  git submodule update --init --depth 1")
    endif()
endforeach()

# All of them go into the program itself, also when the whole build asks for shared libraries: the package
# holds the program only. (SDL's own switches are below; the last lines of this file and the return() put it back.)
set(_ge_shared_libraries "${BUILD_SHARED_LIBS}")
set(BUILD_SHARED_LIBS OFF)

add_subdirectory(third_party/meta-gl EXCLUDE_FROM_ALL SYSTEM)

if(NOT EMSCRIPTEN)
    add_subdirectory(third_party/enet EXCLUDE_FROM_ALL SYSTEM)
    # ENet's own CMake file does not say where its headers are.
    target_include_directories(enet SYSTEM INTERFACE
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/enet/include")
endif()

if(GALAXY_EGGBERT_SERVER_GAMES)
    include("${CMAKE_CURRENT_LIST_DIR}/Curl.cmake")
endif()

if(GALAXY_EGGBERT_SYSTEM_SDL)
    find_package(SDL3 3.4 REQUIRED CONFIG)
    find_package(SDL3_mixer 3.2 REQUIRED CONFIG)
    set(BUILD_SHARED_LIBS "${_ge_shared_libraries}")
    return()
endif()

# SDL inside the game's own file, so that nothing has to be found when it starts. Android is the
# exception: SDL's Java side loads libSDL3.so by its name.
if(ANDROID)
    set(SDL_SHARED ON CACHE BOOL "" FORCE)
    set(SDL_STATIC OFF CACHE BOOL "" FORCE)
else()
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
endif()
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/SDL EXCLUDE_FROM_ALL SYSTEM)

# The game's sounds are WAV and its music is Ogg Vorbis: only those two decoders, both of which
# SDL_mixer has in its own sources.
set(SDLMIXER_VENDORED ON CACHE BOOL "" FORCE)
set(SDLMIXER_DEPS_SHARED OFF CACHE BOOL "" FORCE)
set(SDLMIXER_TESTS OFF CACHE BOOL "" FORCE)
set(SDLMIXER_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDLMIXER_INSTALL OFF CACHE BOOL "" FORCE)
set(SDLMIXER_WAVE ON CACHE BOOL "" FORCE)
set(SDLMIXER_VORBIS_STB ON CACHE BOOL "" FORCE)
foreach(_ge_unused AIFF VOC AU FLAC FLAC_LIBFLAC FLAC_DRFLAC GME MOD MOD_XMP MP3 MP3_DRMP3
                   MP3_MPG123 MIDI MIDI_TIMIDITY MIDI_FLUIDSYNTH OPUS VORBIS_VORBISFILE
                   VORBIS_TREMOR WAVPACK)
    set(SDLMIXER_${_ge_unused} OFF CACHE BOOL "" FORCE)
endforeach()
# SDL_mixer switches -fPIC on for the whole project. Only Android's shared library needs it; elsewhere it keeps
# the compiler from inlining the game's small functions, which made looking through a world twice as slow.
if(NOT ANDROID)
    set(CMAKE_POSITION_INDEPENDENT_CODE OFF CACHE BOOL "" FORCE)
endif()

add_subdirectory(third_party/SDL_mixer EXCLUDE_FROM_ALL SYSTEM)
set(BUILD_SHARED_LIBS "${_ge_shared_libraries}")
