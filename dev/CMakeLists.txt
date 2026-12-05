# Developer tools, not shipped.
add_executable(kathos-snapshot snapshot/main.mm)
target_link_libraries(kathos-snapshot PRIVATE clap "-framework Cocoa" "-framework QuartzCore")
target_compile_options(kathos-snapshot PRIVATE -fobjc-arc)
kathos_cxx20(kathos-snapshot)
