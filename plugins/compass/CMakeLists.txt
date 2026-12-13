kathos_add_plugin(
    NAME kathos-compass
    ID "com.scannou.kathos.compass"
    DISPLAY_NAME "Kathos Compass"
    AU_SUBTYPE "KthC"
    ENTRY "${CMAKE_CURRENT_SOURCE_DIR}/src/Entry.cpp"
    SOURCES src/CompassPlugin.cpp src/CompassEditor.mm
    LINK kathos-render-compass
)
