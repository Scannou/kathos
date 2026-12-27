kathos_add_plugin(
    NAME kathos-tuner
    ID "com.scannou.kathos.tuner"
    DISPLAY_NAME "Kathos Tuner"
    AU_SUBTYPE "KthT"
    ENTRY "${CMAKE_CURRENT_SOURCE_DIR}/src/Entry.cpp"
    SOURCES src/TunerPlugin.cpp src/TunerEditor.cpp
    LINK kathos-render-tuner
)
