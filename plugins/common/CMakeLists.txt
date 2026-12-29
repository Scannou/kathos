# Without the plugins: the analyzers' editors, compiled alone, so that they stay
# portable. To run they need a system's EditorShell and views.
if (NOT KATHOS_BUILD_PLUGINS)
    add_library(kathos-editors-portable STATIC
        ../compass/src/CompassEditor.cpp
        ../meter/src/MeterEditor.cpp
        ../scope/src/ScopeEditor.cpp
        ../spectrogram/src/SpectrogramEditor.cpp
        ../spectrum/src/SpectrumEditor.cpp
        ../tuner/src/TunerEditor.cpp
        ../waveform/src/WaveformEditor.cpp
    )
    target_include_directories(kathos-editors-portable PRIVATE include "${PROJECT_SOURCE_DIR}/libs/clap/include")
    target_link_libraries(kathos-editors-portable PRIVATE kathos-pictures-portable kathos-core kathos-warnings)
    target_compile_definitions(kathos-editors-portable PRIVATE
        KATHOS_VERSION="${PROJECT_VERSION}"
        KATHOS_PROJECT_URL="${KATHOS_PROJECT_URL}"
    )
    kathos_cxx20(kathos-editors-portable)
    return()
endif()

add_library(kathos-plugin-common STATIC src/PluginBase.cpp)
target_include_directories(kathos-plugin-common PUBLIC include
                           # clapwrapper/standalone_features.h, what the apps offer the plugin
                           PRIVATE "${PROJECT_SOURCE_DIR}/libs/clap-wrapper/include")
target_link_libraries(kathos-plugin-common PUBLIC clap kathos-core PRIVATE kathos-warnings)
if (APPLE)
    target_sources(kathos-plugin-common PRIVATE mac/OutputLatency.mm mac/Platform.cpp mac/RepeatingTimer.cpp mac/SystemAudio.mm)
    target_link_libraries(kathos-plugin-common PUBLIC "-framework CoreAudio" "-framework Foundation")
    target_compile_options(kathos-plugin-common PRIVATE $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)
else()
    target_sources(kathos-plugin-common PRIVATE win/OutputLatency.cpp win/Platform.cpp win/RepeatingTimer.cpp win/SystemAudio.cpp)
    target_link_libraries(kathos-plugin-common PUBLIC avrt ole32)
endif()
kathos_cxx20(kathos-plugin-common)
