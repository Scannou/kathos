kathos_add_plugin(
    NAME kathos-spectrum
    ID "com.scannou.kathos.spectrum"
    DISPLAY_NAME "Kathos Spectrum"
    AU_SUBTYPE "KthS"
    ENTRY "${CMAKE_CURRENT_SOURCE_DIR}/src/Entry.cpp"
    SOURCES src/SpectrumPlugin.cpp src/SpectrumEditor.mm
    LINK kathos-render-spectrum
)
