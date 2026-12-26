add_library(kathos-plugin-common STATIC src/PluginBase.cpp src/SystemAudio.mm)
target_include_directories(kathos-plugin-common PUBLIC include
                           # clapwrapper/standalone_features.h, what the apps offer the plugin
                           PRIVATE "${PROJECT_SOURCE_DIR}/libs/clap-wrapper/include")
target_link_libraries(kathos-plugin-common PUBLIC clap kathos-core "-framework CoreAudio" "-framework Foundation"
                      PRIVATE kathos-warnings)
target_compile_options(kathos-plugin-common PRIVATE $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)
kathos_cxx20(kathos-plugin-common)
