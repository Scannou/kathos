# Developer tools, not shipped.
add_executable(kathos-snapshot snapshot/main.mm)
target_link_libraries(kathos-snapshot PRIVATE clap "-framework Cocoa" "-framework QuartzCore")
target_compile_options(kathos-snapshot PRIVATE -fobjc-arc)
kathos_cxx20(kathos-snapshot)

add_executable(kathos-pictures pictures/main.mm pictures/Compass.mm pictures/Meter.mm
               pictures/Tuner.mm pictures/Scope.mm
               pictures/Spectrum.mm pictures/Spectrogram.mm)
target_link_libraries(kathos-pictures PRIVATE kathos-render-compass kathos-render-meter
                      kathos-render-tuner kathos-render-scope
                      kathos-render-spectrum kathos-render-spectrogram kathos-warnings)
target_compile_definitions(kathos-pictures PRIVATE KATHOS_OBJC_SUFFIX=pictures)
target_compile_options(kathos-pictures PRIVATE -fobjc-arc)
kathos_cxx20(kathos-pictures)
