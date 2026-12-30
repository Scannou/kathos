# Developer tools, not shipped.
if (NOT APPLE OR NOT KATHOS_BUILD_PLUGINS)
    if (WIN32)
        add_executable(kathos-samples pictures/win/main.cpp pictures/Samples.cpp pictures/Data.cpp win/Png.cpp)
        target_link_libraries(kathos-samples PRIVATE kathos-pictures-portable kathos-warnings ole32 windowscodecs)
        kathos_cxx20(kathos-samples)

        add_executable(kathos-snapshot snapshot/win/main.cpp win/Png.cpp
                       "${PROJECT_SOURCE_DIR}/plugins/suite/src/FactoryPresets.cpp")
        target_include_directories(kathos-snapshot PRIVATE "${PROJECT_SOURCE_DIR}/libs/clap/include")
        target_link_libraries(kathos-snapshot PRIVATE kathos-core kathos-warnings dbghelp dwmapi ole32 windowscodecs)
        kathos_cxx20(kathos-snapshot)
    endif()
    return()
endif()

add_executable(kathos-snapshot snapshot/main.mm)
target_link_libraries(kathos-snapshot PRIVATE clap "-framework Cocoa" "-framework QuartzCore")
target_compile_options(kathos-snapshot PRIVATE -fobjc-arc)
kathos_cxx20(kathos-snapshot)

# The pages other systems show their settings and dialogs with.
set(pages Controls.cpp DialogPage.cpp SettingsPage.cpp Toolbar.cpp)
list(TRANSFORM pages PREPEND "${PROJECT_SOURCE_DIR}/render/common/src/")
add_executable(kathos-pictures ${pages} pictures/main.mm pictures/Data.cpp pictures/Samples.cpp pictures/Compass.mm pictures/Meter.mm
               pictures/Tuner.mm pictures/Scope.mm
               pictures/Spectrum.mm pictures/Spectrogram.mm pictures/Waveform.mm)
target_link_libraries(kathos-pictures PRIVATE kathos-render-compass kathos-render-meter
                      kathos-render-tuner kathos-render-scope
                      kathos-render-spectrum kathos-render-spectrogram kathos-render-waveform kathos-warnings)
target_compile_definitions(kathos-pictures PRIVATE KATHOS_OBJC_SUFFIX=pictures)
target_compile_options(kathos-pictures PRIVATE -fobjc-arc)
kathos_cxx20(kathos-pictures)
