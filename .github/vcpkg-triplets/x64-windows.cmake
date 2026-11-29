# CI's x64-windows: the repository's own triplet (tools/custom_vcpkg_triplets), building the release libraries only.
# The jobs build RelWithDebInfo, which links the release libraries, so the debug ones would only cost disk space and
# hours on a hosted runner.
include("${CMAKE_CURRENT_LIST_DIR}/../../tools/custom_vcpkg_triplets/x64-windows.cmake")

set(VCPKG_BUILD_TYPE release)
