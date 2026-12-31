# The tests: `ctest --test-dir <build tree>`. Most are small programs in tools/ that check one part
# and return 0 when it is as it should be.

if(EMSCRIPTEN)
    # What is built here is run by Node, with the real files.
    add_link_options(-sNODERAWFS=1)
endif()

# These two also make data, so they are there without the tests, to be built by their names.
# The blocks as CSV for the Python world tools: the committed file follows the C++ table.
add_executable(DumpBlockDefinitions EXCLUDE_FROM_ALL "${PROJECT_SOURCE_DIR}/tools/DumpBlockDefinitions.cpp")
target_link_libraries(DumpBlockDefinitions PRIVATE galaxy_world)
add_executable(GenerateSampleWorld3D EXCLUDE_FROM_ALL "${PROJECT_SOURCE_DIR}/tools/GenerateSampleWorld3D.cpp")
target_link_libraries(GenerateSampleWorld3D PRIVATE galaxy_game)

if(NOT BUILD_TESTING)
    return()
endif()
set_target_properties(DumpBlockDefinitions GenerateSampleWorld3D PROPERTIES EXCLUDE_FROM_ALL OFF)

# galaxy_add_check(<name> [DIRECTORY <folder>] [ARGS <argument>...])
#   Builds tools/<name>.cpp and runs it as the test <name>, in its own empty folder of the build tree
#   or in <folder>.
function(galaxy_add_check name)
    cmake_parse_arguments(PARSE_ARGV 1 CHECK "" "DIRECTORY" "ARGS")
    add_executable(${name} "${PROJECT_SOURCE_DIR}/tools/${name}.cpp")
    target_link_libraries(${name} PRIVATE galaxy_game)
    if(NOT CHECK_DIRECTORY)
        set(CHECK_DIRECTORY "${PROJECT_BINARY_DIR}/verify-run/${name}")
        file(MAKE_DIRECTORY "${CHECK_DIRECTORY}")
    endif()
    add_test(NAME ${name} COMMAND ${name} ${CHECK_ARGS} WORKING_DIRECTORY "${CHECK_DIRECTORY}")
endfunction()

# --- The engine -----------------------------------------------------------------------------------
galaxy_add_check(VerifyFrameClock)

# --- The worlds and the rules ---------------------------------------------------------------------
# Those with a DIRECTORY read files by paths from the repository's root.
galaxy_add_check(VerifyAutoplay)
galaxy_add_check(VerifyBlupiMovement DIRECTORY "${PROJECT_SOURCE_DIR}")
galaxy_add_check(VerifyCameraShake)
galaxy_add_check(VerifyChaseCameraYaw)
galaxy_add_check(VerifyDemoReplay)
galaxy_add_check(VerifyGESaveData)
galaxy_add_check(VerifyGetObjIcon)
galaxy_add_check(VerifyInteractionSystem DIRECTORY "${PROJECT_SOURCE_DIR}")
galaxy_add_check(VerifyLocalization ARGS "${PROJECT_SOURCE_DIR}")
galaxy_add_check(VerifyNetProtocol)
galaxy_add_check(FuzzNetProtocol)
galaxy_add_check(VerifyObjIconAgainstReferenceDoc DIRECTORY "${PROJECT_SOURCE_DIR}")
galaxy_add_check(VerifyObjectModelTable ARGS "${PROJECT_SOURCE_DIR}/avatars3d/objects")
galaxy_add_check(VerifyShippedWorlds ARGS "${PROJECT_SOURCE_DIR}/worlds3d")
galaxy_add_check(VerifyUnverifiedRenderMapping)
# Every shipped demo is of this simulation and of its world's bytes.
add_test(NAME VerifyDemoFiles COMMAND VerifyDemoReplay --shipped
         WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")

# These two read the original game's levels, from a checkout of mobile-eggbert beside this one.
galaxy_add_check(VerifyMoveObjectTypes DIRECTORY "${PROJECT_SOURCE_DIR}")
galaxy_add_check(VerifyBigDecorParsing DIRECTORY "${PROJECT_SOURCE_DIR}")
if(NOT EXISTS "${PROJECT_SOURCE_DIR}/../mobile-eggbert/worlds")
    # ctest lists them as disabled.
    set_tests_properties(VerifyMoveObjectTypes VerifyBigDecorParsing PROPERTIES DISABLED TRUE)
endif()

# --- What is drawn, as far as it can be checked without a graphics card ---------------------------
galaxy_add_check(VerifyDefinitionRegistries)
galaxy_add_check(VerifyEffectParticles)
galaxy_add_check(VerifySceneEffects)
galaxy_add_check(VerifyTerrainAnimDivisor)
galaxy_add_check(VerifyTerrainChunks)
target_compile_definitions(VerifyTerrainChunks PRIVATE GE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
galaxy_add_check(VerifyTerrainLighting)
galaxy_add_check(VerifyTileCoverage)
galaxy_add_check(VerifyTileFaces)
galaxy_add_check(VerifyTileUvBounds)
galaxy_add_check(VerifyUltra)

# --- The screens and the editor -------------------------------------------------------------------
galaxy_add_check(VerifyGEInputPad)
galaxy_add_check(VerifyGEWorldEditor)
galaxy_add_check(VerifyGEEditorDevices)
galaxy_add_check(VerifyGEEditorObjects)
galaxy_add_check(VerifyGEEditorPalette)
galaxy_add_check(VerifyGEEditorStorage)

# --- Data made by tools ---------------------------------------------------------------------------
add_test(NAME VerifyBlockDefinitionsCsv
         COMMAND DumpBlockDefinitions --check "${PROJECT_SOURCE_DIR}/tools/data/blocks.csv")

# The 2x terrain sheet: no cube tile with a line its 1x tile lacks. Skipped without Python's numpy
# and Pillow.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    add_test(NAME Verify2xSheets
             COMMAND ${Python3_EXECUTABLE} "${PROJECT_SOURCE_DIR}/tools/check_2x_sheets.py" "${PROJECT_SOURCE_DIR}")
    set_tests_properties(Verify2xSheets PROPERTIES SKIP_RETURN_CODE 77)
endif()

# --- The game itself, in a virtual screen and without sound ---------------------------------------
find_program(GE_XVFB_RUN xvfb-run)
if(GE_XVFB_RUN AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # The shipped demos played again: a change of the simulation that makes one end differently fails
    # here; then raise kDemoSimulationRevision and record them again (handoff.md, "Main-menu demos").
    add_test(NAME VerifyDemoReplays
             COMMAND "${PROJECT_SOURCE_DIR}/tools/verify_demos.sh" "${PROJECT_BINARY_DIR}")
    set_tests_properties(VerifyDemoReplays PROPERTIES
        ENVIRONMENT "DEMO_RUN=${PROJECT_BINARY_DIR}/verify-demos;LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/leaks-of-others.txt")
    # A death plays its sound once (lava, saw, spike trap of world 999).
    add_test(NAME VerifyDeathSounds
             COMMAND "${PROJECT_SOURCE_DIR}/tools/verify_death_sounds.sh" "${PROJECT_BINARY_DIR}")
    set_tests_properties(VerifyDeathSounds PROPERTIES
        ENVIRONMENT "DEATH_RUN=${PROJECT_BINARY_DIR}/verify-death-sounds;LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/leaks-of-others.txt")
endif()

# --- GoogleTest -----------------------------------------------------------------------------------
if(NOT EMSCRIPTEN)
    include(FetchContent)
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip)
    FetchContent_MakeAvailable(googletest)

    add_executable(GalaxyEggbertWorldsTests
        GalaxyEggbert/BigDecorRecordTests.cpp
        GalaxyEggbert/HintZoneRecordTests.cpp
        GalaxyEggbert/HubDoorsTests.cpp
        GalaxyEggbert/MoveObjectRecordTests.cpp
        GalaxyEggbert/Worlds/BitPackingTests.cpp
        GalaxyEggbert/Worlds/BlockMetadataTest.cpp
        GalaxyEggbert/Worlds/BlockTests.cpp
        GalaxyEggbert/Worlds/ChunkTests.cpp
        GalaxyEggbert/Worlds/WorldTests.cpp)
    target_link_libraries(GalaxyEggbertWorldsTests PRIVATE galaxy_world GTest::gtest_main)
    include(GoogleTest)
    # PRE_TEST: the tests are listed when they are run, not when they are built, so that another
    # system's program can be built where it cannot run.
    gtest_discover_tests(GalaxyEggbertWorldsTests DISCOVERY_MODE PRE_TEST DISCOVERY_TIMEOUT 60)

    # The maths, the models and the pictures, partly against numbers the original libraries gave.
    add_executable(GalaxyEggbertEngineTests
        GalaxyEggbert/Engine/ImageTests.cpp
        GalaxyEggbert/Engine/MathTests.cpp
        GalaxyEggbert/Engine/SkinnedModelTests.cpp)
    target_link_libraries(GalaxyEggbertEngineTests PRIVATE galaxy_engine GTest::gtest_main)
    target_compile_definitions(GalaxyEggbertEngineTests PRIVATE
        GOLDEN_FOLDER="${CMAKE_CURRENT_SOURCE_DIR}/golden"
        MODELS_FOLDER="${PROJECT_SOURCE_DIR}/avatars3d")
    gtest_discover_tests(GalaxyEggbertEngineTests DISCOVERY_MODE PRE_TEST DISCOVERY_TIMEOUT 60)

    # The network game. One test at a time: they share the port on which games are searched.
    add_executable(GalaxyEggbertNetTests
        GalaxyEggbert/Net/LanProtocolTests.cpp
        GalaxyEggbert/Net/LanSessionTests.cpp
        GalaxyEggbert/Net/ServerProtocolTests.cpp
        $<$<BOOL:${GALAXY_EGGBERT_SERVER_GAMES}>:GalaxyEggbert/Net/KeptSignInTests.cpp>)
    target_link_libraries(GalaxyEggbertNetTests PRIVATE galaxy_game enet GTest::gtest_main)
    gtest_discover_tests(GalaxyEggbertNetTests DISCOVERY_MODE PRE_TEST DISCOVERY_TIMEOUT 60 PROPERTIES RESOURCE_LOCK lan)
endif()
