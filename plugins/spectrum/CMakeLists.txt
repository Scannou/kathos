kathos_add_plugin(
    NAME kathos-spectrum
    ID "com.scannou.kathos.analyzer"
    DISPLAY_NAME "Kathos Analyzer"
    AU_SUBTYPE "KthA"
    ENTRY "${CMAKE_CURRENT_SOURCE_DIR}/src/Entry.cpp"
    SOURCES src/SpectrumPlugin.cpp src/SpectrumEditor.cpp
    LINK kathos-render-spectrum
)
