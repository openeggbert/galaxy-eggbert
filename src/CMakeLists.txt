# The game, from the bottom up. Each part may use the ones above it in this file, never below:
#
#   galaxy_world    the worlds, their blocks and objects, and the texts: plain data
#   galaxy_engine   mathematics, graphics, window, input, sound, model files: no rules of the game
#   galaxy_game     the rules of the game, how it is drawn, its editor and its network messages
#   GalaxyEggbert   the program

# --- What every part is compiled with -------------------------------------------------------------
add_library(galaxy_options INTERFACE)
target_compile_features(galaxy_options INTERFACE cxx_std_23)
target_include_directories(galaxy_options INTERFACE
    "${PROJECT_SOURCE_DIR}/include"
    "${PROJECT_SOURCE_DIR}/src"
    "${GALAXY_EGGBERT_GENERATED_INCLUDE_DIR}")
target_compile_definitions(galaxy_options INTERFACE
    GALAXY_EGGBERT_ENABLE_CHEATS=$<BOOL:${GALAXY_EGGBERT_ENABLE_CHEATS}>)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    # -ffp-contract=off: the same results on every processor. Recorded demos and resumed games are
    # played again from their input, so a last digit rounded differently would lead elsewhere.
    target_compile_options(galaxy_options INTERFACE -Wall -Wextra -ffp-contract=off)
endif()
if(GALAXY_EGGBERT_SANITIZE)
    target_compile_options(galaxy_options INTERFACE
        -fsanitize=address,undefined -fno-omit-frame-pointer -g)
    target_link_options(galaxy_options INTERFACE -fsanitize=address,undefined)
endif()

# --- The worlds -----------------------------------------------------------------------------------
add_library(galaxy_world STATIC
    GalaxyEggbert/BigDecorRecord.cpp
    GalaxyEggbert/BlockDefinitionRegistry.cpp
    GalaxyEggbert/HintZoneRecord.cpp
    GalaxyEggbert/HubDoors.cpp
    GalaxyEggbert/MoveObjectRecord.cpp
    GalaxyEggbert/Worlds/BinaryIO.cpp
    GalaxyEggbert/Worlds/BitPacking.cpp
    GalaxyEggbert/Worlds/Chunk.cpp
    GalaxyEggbert/Worlds/World.cpp
    GalaxyEggbert/Game/PlateRotationMetadata.cpp
    GalaxyEggbert/Game/Localization.cpp
    GalaxyEggbert/Game/TranslationsCs.cpp
    GalaxyEggbert/Game/TranslationsDa.cpp
    GalaxyEggbert/Game/TranslationsDe.cpp
    GalaxyEggbert/Game/TranslationsEl.cpp
    GalaxyEggbert/Game/TranslationsEs.cpp
    GalaxyEggbert/Game/TranslationsFi.cpp
    GalaxyEggbert/Game/TranslationsFr.cpp
    GalaxyEggbert/Game/TranslationsHu.cpp
    GalaxyEggbert/Game/TranslationsIt.cpp
    GalaxyEggbert/Game/TranslationsNb.cpp
    GalaxyEggbert/Game/TranslationsNl.cpp
    GalaxyEggbert/Game/TranslationsPl.cpp
    GalaxyEggbert/Game/TranslationsPt.cpp
    GalaxyEggbert/Game/TranslationsRo.cpp
    GalaxyEggbert/Game/TranslationsRu.cpp
    GalaxyEggbert/Game/TranslationsSk.cpp
    GalaxyEggbert/Game/TranslationsSv.cpp
    GalaxyEggbert/Game/TranslationsTr.cpp
    GalaxyEggbert/Game/TranslationsUk.cpp)
target_link_libraries(galaxy_world PUBLIC galaxy_options)

# --- The engine -----------------------------------------------------------------------------------
add_library(galaxy_engine STATIC
    GalaxyEggbert/Assets/Json.cpp
    GalaxyEggbert/Assets/SkinnedModel.cpp
    GalaxyEggbert/Audio/Audio.cpp
    GalaxyEggbert/Input/InputDevices.cpp
    GalaxyEggbert/Math/Frustum.cpp
    GalaxyEggbert/Math/Matrix.cpp
    GalaxyEggbert/Platform/PlayerFolder.cpp
    GalaxyEggbert/Platform/Window.cpp
    GalaxyEggbert/Render/Camera.cpp
    GalaxyEggbert/Render/Device.cpp
    GalaxyEggbert/Render/GpuResource.cpp
    GalaxyEggbert/Render/Image.cpp
    GalaxyEggbert/Render/Material.cpp
    GalaxyEggbert/Render/Mesh.cpp
    GalaxyEggbert/Render/MeshData.cpp
    GalaxyEggbert/Render/ScreenPass.cpp
    GalaxyEggbert/Render/Shader.cpp
    GalaxyEggbert/Render/Texture.cpp)
target_link_libraries(galaxy_engine
    PUBLIC galaxy_options meta-gl::meta-gl # the graphics headers hold MetaGL's handles
    PRIVATE SDL3::SDL3 SDL3_mixer::SDL3_mixer)
if(GALAXY_EGGBERT_GRAPHICS STREQUAL "GL33")
    target_compile_definitions(galaxy_engine PRIVATE GALAXY_EGGBERT_PREFERS_GL33=1)
endif()

# --- The game -------------------------------------------------------------------------------------
add_library(galaxy_game STATIC
    GalaxyEggbert/Game/Autoplay.cpp
    GalaxyEggbert/Game/BlupiController.cpp
    GalaxyEggbert/Game/CameraShake.cpp
    GalaxyEggbert/Game/ChaseCameraYaw.cpp
    GalaxyEggbert/Game/DemoReplay.cpp
    GalaxyEggbert/Game/DirectionalCubeTiles.cpp
    GalaxyEggbert/Game/EffectParticles.cpp
    GalaxyEggbert/Game/Hud.cpp
    GalaxyEggbert/Game/InnerFlatPlateTiles.cpp
    GalaxyEggbert/Game/InnerPillarBoxTiles.cpp
    GalaxyEggbert/Game/InputPad.cpp
    GalaxyEggbert/Game/InteractionSystem.cpp
    GalaxyEggbert/Game/ObjectDefinitionRegistry.cpp
    GalaxyEggbert/Game/ObjectIcons.cpp
    GalaxyEggbert/Game/ObjectModelTable.cpp
    GalaxyEggbert/Game/PostProcess.cpp
    GalaxyEggbert/Game/QuadBatch.cpp
    GalaxyEggbert/Game/ResumeLog.cpp
    GalaxyEggbert/Game/SaveData.cpp
    GalaxyEggbert/Game/SceneShaders.cpp
    GalaxyEggbert/Game/Sound.cpp
    GalaxyEggbert/Game/SurfaceShaders.cpp
    GalaxyEggbert/Game/SwatchUv.cpp
    GalaxyEggbert/Game/TerrainAnimDivisor.cpp
    GalaxyEggbert/Game/TerrainRelief.cpp
    GalaxyEggbert/Game/TerrainRenderer.cpp
    GalaxyEggbert/Game/TextureScale.cpp
    GalaxyEggbert/Game/ThinBarTiles.cpp
    GalaxyEggbert/Game/TileAtlas.cpp
    GalaxyEggbert/Game/TrainingHints.cpp
    GalaxyEggbert/Game/UltraFinish.cpp
    GalaxyEggbert/Game/UserFolder.cpp
    GalaxyEggbert/Game/WorldEffects.cpp
    GalaxyEggbert/Game/WorldRenderer.cpp
    GalaxyEggbert/Game/WorldRuntime.cpp
    GalaxyEggbert/Editor/BoxRegion.cpp
    GalaxyEggbert/Editor/Clipboard.cpp
    GalaxyEggbert/Editor/CustomWorldStorage.cpp
    GalaxyEggbert/Editor/EditCommandStack.cpp
    GalaxyEggbert/Editor/EditorBrowserScreen.cpp
    GalaxyEggbert/Editor/EditorDeviceControls.cpp
    GalaxyEggbert/Editor/EditorHighlightRenderer.cpp
    GalaxyEggbert/Editor/EditorPalette.cpp
    GalaxyEggbert/Editor/EditorPaletteInput.cpp
    GalaxyEggbert/Editor/EditorPaletteLayout.cpp
    GalaxyEggbert/Editor/EditorPaletteRenderer.cpp
    GalaxyEggbert/Editor/GalaxyBrowserScreen.cpp
    GalaxyEggbert/Editor/ObjectPathRenderer.cpp
    GalaxyEggbert/Editor/PaletteCategories.cpp
    GalaxyEggbert/Editor/PlatformFiles.cpp
    GalaxyEggbert/Editor/VoxelRaycast.cpp
    GalaxyEggbert/Editor/WorldEditor.cpp
    GalaxyEggbert/Editor/WorldEditorUpdate.cpp
    GalaxyEggbert/Net/GameSession.cpp
    GalaxyEggbert/Net/LanProtocol.cpp
    GalaxyEggbert/Net/NetProtocol.cpp
    GalaxyEggbert/Net/NetReplication.cpp
    GalaxyEggbert/Net/ServerProtocol.cpp)
target_link_libraries(galaxy_game PUBLIC galaxy_world galaxy_engine)
if(EMSCRIPTEN)
    # A browser has no UDP: no network game there.
    target_sources(galaxy_game PRIVATE GalaxyEggbert/Net/LanUnavailable.cpp)
else()
    target_sources(galaxy_game PRIVATE
        GalaxyEggbert/Net/LanSearch.cpp
        GalaxyEggbert/Net/LanSession.cpp)
    target_link_libraries(galaxy_game PRIVATE enet)
endif()
if(GALAXY_EGGBERT_SERVER_GAMES)
    target_sources(galaxy_game PRIVATE
        GalaxyEggbert/Net/KeptSignIn.cpp
        GalaxyEggbert/Net/OnlineSession.cpp
        GalaxyEggbert/Net/RelayLink.cpp
        GalaxyEggbert/Net/ServerClient.cpp
        GalaxyEggbert/Net/ServerConnection.cpp)
    target_link_libraries(galaxy_game PRIVATE CURL::libcurl $<$<BOOL:${WIN32}>:crypt32>)
else()
    target_sources(galaxy_game PRIVATE GalaxyEggbert/Net/OnlineUnavailable.cpp)
endif()

# --- The program ----------------------------------------------------------------------------------
if(ANDROID)
    # Android's Java side (SDLActivity) loads the game as libmain.so and calls its main().
    add_library(GalaxyEggbert SHARED)
    set_target_properties(GalaxyEggbert PROPERTIES OUTPUT_NAME main)
    target_sources(GalaxyEggbert PRIVATE GalaxyEggbert/App/AndroidAssets.cpp)
    target_link_libraries(GalaxyEggbert PRIVATE android log)
else()
    add_executable(GalaxyEggbert)
    # Beside the build tree's root, where the scripts and the game's folders are.
    set_target_properties(GalaxyEggbert PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
endif()
target_sources(GalaxyEggbert PRIVATE
    GalaxyEggbert/App/main.cpp
    GalaxyEggbert/App/GalaxyEggbertGame.cpp
    GalaxyEggbert/App/GalaxyEggbertGameDemo.cpp
    GalaxyEggbert/App/GalaxyEggbertGameDraw.cpp
    GalaxyEggbert/App/GalaxyEggbertGameLoad.cpp
    GalaxyEggbert/App/GalaxyEggbertGameLoop.cpp
    GalaxyEggbert/App/GalaxyEggbertGameMissions.cpp
    GalaxyEggbert/App/GalaxyEggbertGameNet.cpp
    GalaxyEggbert/App/GalaxyEggbertGameScene.cpp
    GalaxyEggbert/App/GalaxyEggbertGameUpdate.cpp
    GalaxyEggbert/App/NetSession.cpp)
target_link_libraries(GalaxyEggbert PRIVATE galaxy_game SDL3::SDL3)

if(EMSCRIPTEN)
    set(_ge_web "${PROJECT_SOURCE_DIR}/cmake/web")
    set_target_properties(GalaxyEggbert PROPERTIES
        SUFFIX ".html"
        LINK_DEPENDS "${_ge_web}/shell.html")
    target_link_options(GalaxyEggbert PRIVATE
        -sINITIAL_MEMORY=268435456
        -sNO_EXIT_RUNTIME=1
        -sMIN_WEBGL_VERSION=2
        -sMAX_WEBGL_VERSION=2
        -lidbfs.js
        "SHELL:--shell-file ${_ge_web}/shell.html")
endif()

# The pictures, worlds, models and sounds it reads.
include("${PROJECT_SOURCE_DIR}/cmake/Assets.cmake")

# The main menu shows the version and when this build was made. Last, so that the stamp follows
# every source and library above.
ge_add_build_stamp(GalaxyEggbert)
