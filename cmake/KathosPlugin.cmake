# Shared compile options and the per-plugin assembly helper.

add_library(kathos-warnings INTERFACE)
if (MSVC)
    # 4068: "#pragma mark", which only Clang knows. /utf-8 is no warning flag,
    # but every target of ours needs it: strings are UTF-8, as elsewhere, and
    # not in the code page of the PC, which has no flat sign.
    target_compile_options(kathos-warnings INTERFACE /W4 /wd4068 /utf-8)
else()
    target_compile_options(kathos-warnings INTERFACE
        -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion
        $<$<CXX_COMPILER_ID:GNU>:-Wno-unknown-pragmas>
    )
endif()

# Shown as the creator/manufacturer in hosts (CLAP vendor, VST3 vendor, AU name).
set(KATHOS_VENDOR "Kathos")
set(KATHOS_PROJECT_URL "https://github.com/Scannou/kathos")

# Compile a target of ours as C++20 without exporting the requirement.
function(kathos_cxx20 target)
    set_target_properties(${target} PROPERTIES CXX_STANDARD 20 OBJCXX_STANDARD 20)
endfunction()

# kathos_add_plugin(NAME <name> ID <clap id> DISPLAY_NAME <name> AU_SUBTYPE <4cc>
#                ENTRY <entry.cpp> SOURCES <impl sources...> [LINK <libs...>])
#
# The standalone app takes its icon from assets/brand/app-icons/<NAME>.icns, on
# Windows .ico (scripts/icons.sh renders them from the SVG beside them).
#
# Builds <NAME>-impl (static lib holding the whole plugin) and, through
# clap-wrapper's make_clapfirst_plugins, <NAME>_clap/_vst3/_auv2/_standalone
# plus the umbrella <NAME>_all target. There is no AU on Windows, and no app
# with MinGW, which clap-wrapper's does not build with.
function(kathos_add_plugin)
    cmake_parse_arguments(P "" "NAME;ID;DISPLAY_NAME;AU_SUBTYPE;ENTRY" "SOURCES;LINK" ${ARGN})

    set(impl ${P_NAME}-impl)
    add_library(${impl} STATIC ${P_SOURCES} "${PROJECT_SOURCE_DIR}/plugins/common/src/GeneralForm.cpp")
    if (APPLE)
        # It uses the render library's classes, named per plugin.
        target_sources(${impl} PRIVATE "${PROJECT_SOURCE_DIR}/plugins/common/mac/AppSettings.mm")
        target_compile_options(${impl} PRIVATE $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)
    else()
        target_sources(${impl} PRIVATE "${PROJECT_SOURCE_DIR}/plugins/common/win/AppSettings.cpp")
    endif()
    # LINK libraries go in PRIVATE: the render libraries carry sources, which
    # must compile into this impl only, not again into every format target.
    target_link_libraries(${impl} PUBLIC kathos-plugin-common PRIVATE ${P_LINK} kathos-warnings)
    kathos_cxx20(${impl})
    # Per-plugin, per-version suffix for Objective-C class names (ObjCNames.h).
    string(MAKE_C_IDENTIFIER "${P_DISPLAY_NAME}_${PROJECT_VERSION}" objc_suffix)
    target_compile_definitions(${impl} PRIVATE
        KATHOS_OBJC_SUFFIX=${objc_suffix}
        KATHOS_PLUGIN_ID="${P_ID}"
        KATHOS_PLUGIN_NAME="${P_DISPLAY_NAME}"
        KATHOS_VERSION="${PROJECT_VERSION}"
        KATHOS_VENDOR="${KATHOS_VENDOR}"
        KATHOS_PROJECT_URL="${KATHOS_PROJECT_URL}"
    )

    set(standalone "")
    if (APPLE OR MSVC)
        set(standalone STANDALONE_CONFIGURATIONS standalone "${P_DISPLAY_NAME}" "${P_ID}"
                       STANDALONE_WINDOWS_ICON "${PROJECT_SOURCE_DIR}/assets/brand/app-icons/${P_NAME}.ico")
    endif()
    make_clapfirst_plugins(
        TARGET_NAME ${P_NAME}
        IMPL_TARGET ${impl}
        OUTPUT_NAME "${P_DISPLAY_NAME}"
        ENTRY_SOURCE "${P_ENTRY}"

        BUNDLE_IDENTIFIER "${P_ID}"
        BUNDLE_VERSION "${PROJECT_VERSION}"

        COPY_AFTER_BUILD ${KATHOS_COPY_AFTER_BUILD}

        PLUGIN_FORMATS CLAP VST3 AUV2
        ASSET_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins"

        AUV2_MANUFACTURER_NAME "${KATHOS_VENDOR}"
        AUV2_MANUFACTURER_CODE "Scnu"
        AUV2_SUBTYPE_CODE "${P_AU_SUBTYPE}"
        AUV2_INSTRUMENT_TYPE "aufx"

        ${standalone}
    )
    if (NOT APPLE)
        return()
    endif()

    # Bundle metadata clap-wrapper leaves empty or derives from the name.
    set(copyright "Copyright (c) 2026 Scannou. MIT License.")
    foreach(format clap vst3 auv2)
        set_target_properties(${P_NAME}_${format} PROPERTIES MACOSX_BUNDLE_COPYRIGHT "${copyright}")
    endforeach()
    set(icon "${PROJECT_SOURCE_DIR}/assets/brand/app-icons/${P_NAME}.icns")
    target_sources(${P_NAME}_standalone PRIVATE "${icon}")
    set_source_files_properties("${icon}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(${P_NAME}_standalone PROPERTIES
        MACOSX_BUNDLE_INFO_PLIST "${PROJECT_SOURCE_DIR}/cmake/Standalone-Info.plist.in"
        MACOSX_BUNDLE_GUI_IDENTIFIER "${P_ID}.standalone"
        MACOSX_BUNDLE_COPYRIGHT "${copyright}"
        MACOSX_BUNDLE_ICON_FILE "${P_NAME}.icns"
    )
endfunction()
