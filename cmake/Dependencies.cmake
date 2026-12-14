# Dependencies of Shiori, resolved with FetchContent by git tag.
#
# Irodori is the only dependency. Pin an exact vX.Y.Z tag: override with
#   -DIRODORI_TAG=vX.Y.Z
# or point at a local checkout with the built-in CMake variable
#   -DFETCHCONTENT_SOURCE_DIR_IRODORI=/path/to/Irodori
# (see docs/development.md).
include(FetchContent)

set(IRODORI_TAG "v0.3.0" CACHE STRING "Irodori git tag to fetch (use a vX.Y.Z tag)")

# A consuming project may already provide Irodori; then it is reused as is.
if(NOT TARGET Irodori::irodori)
  FetchContent_Declare(irodori
    GIT_REPOSITORY https://github.com/Skpow1234/Irodori.git
    GIT_TAG        ${IRODORI_TAG})
  FetchContent_MakeAvailable(irodori)   # provides Irodori::irodori
endif()
