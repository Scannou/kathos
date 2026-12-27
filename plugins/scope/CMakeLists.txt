kathos_add_plugin(
    NAME kathos-scope
    ID "com.scannou.kathos.vectorscope"
    DISPLAY_NAME "Kathos Vectorscope"
    AU_SUBTYPE "KthV"
    ENTRY "${CMAKE_CURRENT_SOURCE_DIR}/src/Entry.cpp"
    SOURCES src/ScopePlugin.cpp src/ScopeEditor.cpp
    LINK kathos-render-scope
)
