kathos_add_plugin(
    NAME kathos-waveform
    ID "com.scannou.kathos.waveform"
    DISPLAY_NAME "Kathos Waveform"
    AU_SUBTYPE "KthW"
    ENTRY "${CMAKE_CURRENT_SOURCE_DIR}/src/Entry.cpp"
    SOURCES src/WaveformPlugin.cpp src/WaveformEditor.cpp
    LINK kathos-render-waveform
)
