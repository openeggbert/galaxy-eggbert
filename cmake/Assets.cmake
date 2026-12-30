# The files the game reads while it runs: Content/, worlds3d/, textures3d/ and avatars3d/.
#
# Natively they are copied beside the program after it is linked, changed files only. On the web they
# are packed into the page's own file system. Android's are packed by Gradle (android/app/build.gradle).

function(ge_stage_runtime_directory name)
    add_custom_command(TARGET GalaxyEggbert POST_BUILD
        COMMAND "${CMAKE_COMMAND}"
            "-DGE_COPY_SOURCE=${PROJECT_SOURCE_DIR}/${name}"
            "-DGE_COPY_DESTINATION=$<TARGET_FILE_DIR:GalaxyEggbert>/${name}"
            -P "${PROJECT_SOURCE_DIR}/cmake/CopyDirectoryIfDifferent.cmake"
        COMMENT "Updating ${name}/ (changed files only)"
        VERBATIM)
endfunction()

if(EMSCRIPTEN)
    foreach(_ge_directory Content/icons Content/backgrounds Content/sounds Content/demos
                          worlds3d textures3d avatars3d)
        target_link_options(GalaxyEggbert PRIVATE
            "SHELL:--preload-file ${PROJECT_SOURCE_DIR}/${_ge_directory}@/${_ge_directory}")
    endforeach()
    # The music (27 MB) is not packed: it is served beside the page, and the game fetches a track
    # when a world first plays it (GalaxyEggbertGame::UpdateMusic).
    ge_stage_runtime_directory(Content/music)
elseif(NOT ANDROID)
    foreach(_ge_directory Content worlds3d textures3d avatars3d)
        ge_stage_runtime_directory(${_ge_directory})
    endforeach()
endif()
