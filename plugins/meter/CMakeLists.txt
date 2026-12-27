kathos_add_plugin(
    NAME kathos-meter
    ID "com.scannou.kathos.meter"
    DISPLAY_NAME "Kathos Meter"
    AU_SUBTYPE "KthM"
    ENTRY "${CMAKE_CURRENT_SOURCE_DIR}/src/Entry.cpp"
    SOURCES src/MeterPlugin.cpp src/MeterMeasurement.cpp src/MeterEditor.cpp
    LINK kathos-render-meter
)
