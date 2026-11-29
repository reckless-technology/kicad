# Stage the bitmap folder for the image archive with the Kictium art laid over the project manager's icons and the
# splash. Run in script mode by resources/bitmaps_png/CMakeLists.txt when KICTIUM_BRANDING is on:
#
#   cmake -DBITMAP_DIR=<resources/bitmaps_png/png> -DKICTIUM_PNG_DIR=<resources/kictium/png> -DSTAGE_DIR=<out> -P ...
#
# The KiCad files stay as they are in the source tree: only the staged copy, and so the archive, carries Kictium's
# renders under the names the program asks for. icon_kicad and icon_kicad_nightly in every theme and size become the
# Kictium icon of the same pixel size (the last number in the file name), and every splash becomes the Kictium splash.

file( REMOVE_RECURSE "${STAGE_DIR}" )
file( COPY "${BITMAP_DIR}/" DESTINATION "${STAGE_DIR}" )

file( GLOB _icon_files RELATIVE "${BITMAP_DIR}" "${BITMAP_DIR}/icon_kicad*.png" )

foreach( _icon_file ${_icon_files} )
    if( _icon_file MATCHES "^icon_kicad(_nightly)?(_16|_24|_32)?(_dark|_reckless)?(_[0-9]+)?\\.png$" )
        string( REGEX MATCH "_([0-9]+)\\.png$" _unused "${_icon_file}" )
        set( _kictium_file "${KICTIUM_PNG_DIR}/kictium-kicad-${CMAKE_MATCH_1}.png" )

        if( NOT EXISTS "${_kictium_file}" )
            message( FATAL_ERROR "No Kictium icon of ${CMAKE_MATCH_1} px for ${_icon_file}" )
        endif()

        file( COPY_FILE "${_kictium_file}" "${STAGE_DIR}/${_icon_file}" )
    endif()
endforeach()

foreach( _splash splash.png splash_dark.png splash_reckless.png )
    file( COPY_FILE "${KICTIUM_PNG_DIR}/kictium-splash.png" "${STAGE_DIR}/${_splash}" )
endforeach()
