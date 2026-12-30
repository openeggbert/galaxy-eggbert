# The Linux package: `cpack` in the build tree makes GalaxyEggbert-<version>-linux-<processor>.tar.gz,
# a folder that runs where it is unpacked. The game finds its files in the working folder, so a small
# script enters the folder first. SDL is inside the program; the graphics driver and the C++ library
# are the system's.

configure_file("${PROJECT_SOURCE_DIR}/packaging/run-galaxy-eggbert.sh.in"
               "${PROJECT_BINARY_DIR}/run-galaxy-eggbert" @ONLY)

install(TARGETS GalaxyEggbert RUNTIME DESTINATION "." COMPONENT Runtime)
install(PROGRAMS "${PROJECT_BINARY_DIR}/run-galaxy-eggbert" DESTINATION "." COMPONENT Runtime)
install(DIRECTORY Content worlds worlds3d textures3d avatars3d
    DESTINATION "." USE_SOURCE_PERMISSIONS COMPONENT Runtime)
install(FILES LICENSE VERSION.txt packaging/THIRD_PARTY.txt packaging/RELEASE_NOTES.md
    DESTINATION "." COMPONENT Runtime)
install(FILES packaging/README-linux-bundle.md
    DESTINATION "." RENAME "README-Linux.md" COMPONENT Runtime)
foreach(_ge_library meta-gl SDL SDL_mixer)
    install(DIRECTORY "third_party/${_ge_library}/" DESTINATION "licenses/${_ge_library}"
        COMPONENT Runtime
        FILES_MATCHING
        PATTERN "LICENSE*" PATTERN "NOTICE*"
        PATTERN "*/*" EXCLUDE)
endforeach()

set(CPACK_GENERATOR "TGZ")
set(CPACK_PACKAGE_NAME "GalaxyEggbert")
set(CPACK_PACKAGE_FILE_NAME
    "GalaxyEggbert-${GALAXY_EGGBERT_VERSION_STRING}-linux-${CMAKE_SYSTEM_PROCESSOR}")
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON)
# Only the game: the libraries' own install rules are left out.
set(CPACK_COMPONENTS_ALL Runtime)
set(CPACK_INSTALL_CMAKE_PROJECTS "${CMAKE_BINARY_DIR};${CMAKE_PROJECT_NAME};Runtime;/")
include(CPack)
