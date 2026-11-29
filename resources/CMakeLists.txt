#################################################
# Generate platform metadata files
#################################################
if( APPLE )
    # The house accent color (KICAD_HOUSE_THEME) sets a variable the Info.plist templates use, so it comes first
    include( ${KICAD_CMAKE_MODULE_PATH}/KiCadMacAccentColor.cmake )

    #TODO Generate this at runtime as well
    include( ${KICAD_CMAKE_MODULE_PATH}/WritePlatformMetadata_macos.cmake )
elseif( UNIX )
    include( ${KICAD_CMAKE_MODULE_PATH}/KiCadAppNames.cmake )

    # Add the command to configure the linux metainfo file with the version information
    add_custom_command(
        OUTPUT ${PROJECT_BINARY_DIR}/resources/linux/metainfo/org.kicad.kicad.metainfo.xml.in
        COMMAND ${CMAKE_COMMAND}
            -DSRC_PATH=${PROJECT_SOURCE_DIR}
            -DBUILD_PATH=${PROJECT_BINARY_DIR}
            -DKICAD_CMAKE_MODULE_PATH=${PROJECT_SOURCE_DIR}/cmake
            -DKICAD_APP_NAME=${KICAD_APP_NAME}
            -DKICAD_PROVIDES_APP_ID=${KICAD_PROVIDES_APP_ID}
            -P ${KICAD_CMAKE_MODULE_PATH}/BuildSteps/WritePlatformMetadata_linux.cmake
        DEPENDS ${KICAD_CMAKE_MODULE_PATH}/BuildSteps/WritePlatformMetadata_linux.cmake
        COMMENT "Configuring Linux metainfo"
        )

    # Read the metainfo from the binary directory because it has been configured by Cmake already
    # to have the version string in it
    linux_metadata_translation( ${PROJECT_BINARY_DIR}/resources/linux/metainfo/org.kicad.kicad.metainfo.xml.in
                                ${PROJECT_BINARY_DIR}/resources/linux/metainfo/${KICAD_APP_NAME}.metainfo.xml
                                ${PROJECT_SOURCE_DIR}/translation/pofiles )

    # House fixed-width font (Reckless build): "monospace" resolves to Monaspace Xenon in KiCad's own processes only. The
    # desktop entries start every program through env with FONTCONFIG_FILE pointing at a file from this prefix, so
    # nothing outside KiCad changes, and a build without the option is untouched. The proportional font is not set
    # here: on X11 GTK takes it from the desktop's XSETTINGS, which no environment variable or settings file
    # beats without touching other programs.
    if( KICAD_HOUSE_FONTS )
        configure_file( ${PROJECT_SOURCE_DIR}/resources/linux/fonts/fonts.conf.in
                        ${PROJECT_BINARY_DIR}/resources/linux/fonts/fonts.conf
                        @ONLY )
        install( FILES ${PROJECT_BINARY_DIR}/resources/linux/fonts/fonts.conf
                 DESTINATION ${CMAKE_INSTALL_DATADIR}/kicad/fonts
                 COMPONENT resources )
        set( KICAD_DESKTOP_EXEC_ENV
             "env FONTCONFIG_FILE=${CMAKE_INSTALL_FULL_DATADIR}/kicad/fonts/fonts.conf " )
    else()
        set( KICAD_DESKTOP_EXEC_ENV "" )
    endif()

    # All the desktop files take two passes: First they are configured to replace the variables,
    # then they are translated from the binary directory
    configure_file( ${PROJECT_SOURCE_DIR}/resources/linux/launchers/org.kicad.eeschema.desktop.in
                    ${PROJECT_BINARY_DIR}/resources/linux/launchers/org.kicad.eeschema.desktop.in
                    @ONLY )
    linux_metadata_translation( ${PROJECT_BINARY_DIR}/resources/linux/launchers/org.kicad.eeschema.desktop.in
                                ${PROJECT_BINARY_DIR}/resources/linux/launchers/${KICAD_APP_PREFIX}.eeschema.desktop
                                ${PROJECT_SOURCE_DIR}/translation/pofiles )

    configure_file( ${PROJECT_SOURCE_DIR}/resources/linux/launchers/org.kicad.gerbview.desktop.in
                    ${PROJECT_BINARY_DIR}/resources/linux/launchers/org.kicad.gerbview.desktop.in
                    @ONLY )
    linux_metadata_translation( ${PROJECT_BINARY_DIR}/resources/linux/launchers/org.kicad.gerbview.desktop.in
                                ${PROJECT_BINARY_DIR}/resources/linux/launchers/${KICAD_APP_PREFIX}.gerbview.desktop
                                ${PROJECT_SOURCE_DIR}/translation/pofiles )

    configure_file( ${PROJECT_SOURCE_DIR}/resources/linux/launchers/org.kicad.kicad.desktop.in
                    ${PROJECT_BINARY_DIR}/resources/linux/launchers/org.kicad.kicad.desktop.in
                    @ONLY )
    linux_metadata_translation( ${PROJECT_BINARY_DIR}/resources/linux/launchers/org.kicad.kicad.desktop.in
                                ${PROJECT_BINARY_DIR}/resources/linux/launchers/${KICAD_APP_NAME}.desktop
                                ${PROJECT_SOURCE_DIR}/translation/pofiles )

    configure_file( ${PROJECT_SOURCE_DIR}/resources/linux/launchers/org.kicad.pcbcalculator.desktop.in
                    ${PROJECT_BINARY_DIR}/resources/linux/launchers/org.kicad.pcbcalculator.desktop.in
                    @ONLY )
    linux_metadata_translation( ${PROJECT_BINARY_DIR}/resources/linux/launchers/org.kicad.pcbcalculator.desktop.in
                                ${PROJECT_BINARY_DIR}/resources/linux/launchers/${KICAD_APP_PREFIX}.pcbcalculator.desktop
                                ${PROJECT_SOURCE_DIR}/translation/pofiles )

    configure_file( ${PROJECT_SOURCE_DIR}/resources/linux/launchers/org.kicad.pcbnew.desktop.in
                    ${PROJECT_BINARY_DIR}/resources/linux/launchers/org.kicad.pcbnew.desktop.in
                    @ONLY )
    linux_metadata_translation( ${PROJECT_BINARY_DIR}/resources/linux/launchers/org.kicad.pcbnew.desktop.in
                                ${PROJECT_BINARY_DIR}/resources/linux/launchers/${KICAD_APP_PREFIX}.pcbnew.desktop
                                ${PROJECT_SOURCE_DIR}/translation/pofiles )

    # Translate the MIME info, which are read from the source directory...
    linux_metadata_translation( ${PROJECT_SOURCE_DIR}/resources/linux/mime/kicad-gerbers.xml.in
                                ${PROJECT_BINARY_DIR}/resources/linux/mime/${KICAD_MIME_FILE_PREFIX}-gerbers.xml
                                ${PROJECT_SOURCE_DIR}/translation/pofiles )

    # ...except for the KiCad MIME info, which is also configured first to replace variables
    configure_file( ${PROJECT_SOURCE_DIR}/resources/linux/mime/kicad-kicad.xml.in
                    ${PROJECT_BINARY_DIR}/resources/linux/mime/kicad-kicad.xml.in
                    @ONLY )
    linux_metadata_translation( ${PROJECT_BINARY_DIR}/resources/linux/mime/kicad-kicad.xml.in
                                ${PROJECT_BINARY_DIR}/resources/linux/mime/${KICAD_MIME_FILE_PREFIX}-kicad.xml
                                ${PROJECT_SOURCE_DIR}/translation/pofiles )

    add_custom_target( metadata ALL
                       DEPENDS ${PROJECT_BINARY_DIR}/resources/linux/metainfo/${KICAD_APP_NAME}.metainfo.xml
                               ${PROJECT_BINARY_DIR}/resources/linux/launchers/${KICAD_APP_PREFIX}.eeschema.desktop
                               ${PROJECT_BINARY_DIR}/resources/linux/launchers/${KICAD_APP_PREFIX}.gerbview.desktop
                               ${PROJECT_BINARY_DIR}/resources/linux/launchers/${KICAD_APP_NAME}.desktop
                               ${PROJECT_BINARY_DIR}/resources/linux/launchers/${KICAD_APP_PREFIX}.pcbcalculator.desktop
                               ${PROJECT_BINARY_DIR}/resources/linux/launchers/${KICAD_APP_PREFIX}.pcbnew.desktop
                               ${PROJECT_BINARY_DIR}/resources/linux/mime/${KICAD_MIME_FILE_PREFIX}-gerbers.xml
                               ${PROJECT_BINARY_DIR}/resources/linux/mime/${KICAD_MIME_FILE_PREFIX}-kicad.xml
                      )


    # Copy icons to binary dir, where they can be renamed for flatpak, if needed
    file( COPY ${PROJECT_SOURCE_DIR}/resources/linux/icons/
          DESTINATION ${PROJECT_BINARY_DIR}/resources/linux/icons
          FILES_MATCHING
          PATTERN "*.png"
          PATTERN "*.svg"
          )

    if( KICTIUM_BRANDING )
        # Kictium's icons go in under the names the launchers ask for, over KiCad's, so the .desktop files and the
        # flatpak renaming below need no change. Each is the program's own: the project manager's Kt, the schematic
        # editor's Sc, and so on.
        foreach( _KICTIUM_PROGRAM kicad eeschema pcbnew gerbview pcbcalculator )
            foreach( _KICTIUM_SIZE 16 24 32 48 64 128 256 512 )
                configure_file( ${PROJECT_SOURCE_DIR}/resources/kictium/png/kictium-${_KICTIUM_PROGRAM}-${_KICTIUM_SIZE}.png
                                ${PROJECT_BINARY_DIR}/resources/linux/icons/hicolor/${_KICTIUM_SIZE}x${_KICTIUM_SIZE}/apps/${_KICTIUM_PROGRAM}.png
                                COPYONLY )
            endforeach()

            if( _KICTIUM_PROGRAM STREQUAL "kicad" )
                set( _KICTIUM_SVG ${PROJECT_SOURCE_DIR}/resources/kictium/kictium-svg11.svg )
            else()
                set( _KICTIUM_SVG ${PROJECT_SOURCE_DIR}/resources/kictium/variants/kictium-${_KICTIUM_PROGRAM}.svg )
            endif()

            configure_file( ${_KICTIUM_SVG}
                            ${PROJECT_BINARY_DIR}/resources/linux/icons/hicolor/scalable/apps/${_KICTIUM_PROGRAM}.svg
                            COPYONLY )
        endforeach()
    endif()

    if( KICAD_BUILD_FLATPAK )
        # Rename all icons to start with KICAD_ICON_PREFIX
        file( GLOB_RECURSE _ALL_ICONS
              LIST_DIRECTORIES false
              ${PROJECT_BINARY_DIR}/resources/linux/icons/*.png
              ${PROJECT_BINARY_DIR}/resources/linux/icons/*.svg
              )
        foreach( _ICON ${_ALL_ICONS} )
            get_filename_component( _ICON_PATH ${_ICON} DIRECTORY )
            get_filename_component( _ICON_NAME ${_ICON} NAME_WE )
            get_filename_component( _ICON_EXT ${_ICON} EXT )
            if( _ICON_NAME STREQUAL "kicad" )
                set( _RENAMED_ICON "${_ICON_PATH}/${KICAD_APP_NAME}${_ICON_EXT}" )
            else()
                set( _RENAMED_ICON "${_ICON_PATH}/${KICAD_ICON_PREFIX}.${_ICON_NAME}${_ICON_EXT}" )
            endif()
            file( RENAME ${_ICON} ${_RENAMED_ICON} )
        endforeach()
    endif()

    # Install icons from binary dir, as they might have been renamed above
    install( DIRECTORY ${PROJECT_BINARY_DIR}/resources/linux/icons/
             DESTINATION ${CMAKE_INSTALL_DATADIR}/icons
             COMPONENT resources
             FILES_MATCHING
             PATTERN "${KICAD_ICON_PREFIX}*.png"
             PATTERN "${KICAD_ICON_PREFIX}*.svg"
             )

    # Install MIME type files
    install( DIRECTORY ${PROJECT_BINARY_DIR}/resources/linux/mime/
             DESTINATION ${CMAKE_INSTALL_DATADIR}/mime/packages
             COMPONENT resources
             FILES_MATCHING
             PATTERN "*.xml"
             PATTERN "*.in" EXCLUDE
             )

    # Install application launchers (.desktop files)
    install( DIRECTORY ${PROJECT_BINARY_DIR}/resources/linux/launchers/
             DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
             COMPONENT resources
             FILES_MATCHING
             PATTERN "*.desktop"
             PATTERN "*.in" EXCLUDE
             )

    # Install appstream metadata (app store entry)
    install( DIRECTORY ${PROJECT_BINARY_DIR}/resources/linux/metainfo/
             DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo
             COMPONENT resources
             FILES_MATCHING
             PATTERN "*metainfo.xml"
             PATTERN "*.in" EXCLUDE
             )

    # Install bash completion
    install( FILES ${PROJECT_SOURCE_DIR}/resources/linux/autocomplete/kicad-cli-completion.bash
             DESTINATION ${CMAKE_INSTALL_DATADIR}/bash-completion/completions
             RENAME kicad-cli
             COMPONENT resources
             )

    # Install zsh completion
    install( FILES ${PROJECT_SOURCE_DIR}/resources/linux/autocomplete/_kicad-cli
             DESTINATION ${CMAKE_INSTALL_DATADIR}/zsh/site-functions
             COMPONENT resources
             )
endif()

add_subdirectory(bitmaps_png)
add_subdirectory(project_template)
# House fonts (Reckless build): Noto Serif and Monaspace Xenon, with their OFL texts, install into KiCad's data
# directory on every platform (inside the bundle's SharedSupport on macOS), where KiCad registers them with its own
# fontconfig at startup (FONTCONFIG::AddApplicationFontDirectory). A build without the option installs none.
if( KICAD_HOUSE_FONTS )
    file( GLOB _KICAD_HOUSE_FONT_FILES
          ${PROJECT_SOURCE_DIR}/resources/fonts/house/*.ttf
          ${PROJECT_SOURCE_DIR}/resources/fonts/house/*.otf
          ${PROJECT_SOURCE_DIR}/resources/fonts/house/OFL-*.txt )

    install( FILES ${_KICAD_HOUSE_FONT_FILES}
             DESTINATION ${KICAD_DATA}/fonts/house
             COMPONENT resources )

    # A build tree run from its own directory (KICAD_RUN_FROM_BUILD_DIR, and the tests) finds data in the build root
    file( COPY ${_KICAD_HOUSE_FONT_FILES} DESTINATION ${PROJECT_BINARY_DIR}/fonts/house )
endif()
