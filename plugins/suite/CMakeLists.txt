# Every analyzer in one window: the editors of the other plugins are compiled
# into this one too, beside its own.
kathos_add_plugin(
    NAME kathos-suite
    ID "com.scannou.kathos.suite"
    DISPLAY_NAME "Kathos Suite"
    AU_SUBTYPE "KthU"
    ENTRY "${CMAKE_CURRENT_SOURCE_DIR}/src/Entry.cpp"
    SOURCES
        src/SuitePlugin.cpp
        src/FactoryPresets.cpp
        src/SuiteEditor.cpp
        ../spectrum/src/SpectrumEditor.cpp
        ../scope/src/ScopeEditor.cpp
        ../spectrogram/src/SpectrogramEditor.cpp
        ../meter/src/MeterEditor.cpp
        ../meter/src/MeterMeasurement.cpp
        ../tuner/src/TunerEditor.cpp
        ../compass/src/CompassEditor.cpp
        ../waveform/src/WaveformEditor.cpp
    LINK kathos-render-suite kathos-render-spectrum kathos-render-scope kathos-render-spectrogram kathos-render-meter
         kathos-render-tuner kathos-render-compass kathos-render-waveform
)
target_include_directories(kathos-suite-impl PRIVATE ../spectrum/src ../scope/src ../spectrogram/src ../meter/src
                           ../tuner/src ../compass/src ../waveform/src)
