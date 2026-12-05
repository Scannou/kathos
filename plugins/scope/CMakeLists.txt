kathos_add_plugin(
    NAME kathos-scope
    ID "com.scannou.kathos.scope"
    DISPLAY_NAME "Kathos Scope"
    AU_SUBTYPE "KthV"
    ENTRY "${CMAKE_CURRENT_SOURCE_DIR}/src/Entry.cpp"
    SOURCES src/ScopePlugin.cpp src/ScopeEditor.mm
    LINK kathos-render-scope
)
