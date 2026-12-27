kathos_add_plugin(
    NAME kathos-spectrogram
    ID "com.scannou.kathos.spectrogram"
    DISPLAY_NAME "Kathos Spectrogram"
    AU_SUBTYPE "KthG"
    ENTRY "${CMAKE_CURRENT_SOURCE_DIR}/src/Entry.cpp"
    SOURCES src/SpectrogramPlugin.cpp src/SpectrogramEditor.cpp
    LINK kathos-render-spectrogram
)
