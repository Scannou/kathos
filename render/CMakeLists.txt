# AppKit rendering, and the pictures drawn through Canvas.h, which are plain
# C++ (.cpp). INTERFACE libraries carrying their sources: each plugin
# compiles them itself, with its own KATHOS_OBJC_SUFFIX, so the Objective-C class
# names never clash between plugins loaded into one host (see ObjCNames.h).

# The brand logo's outline SVGs, embedded as strings (LogoData.h).
set(kathos_logo_dir ${PROJECT_SOURCE_DIR}/assets/brand/kathos-logo/outline)
file(READ ${kathos_logo_dir}/kathos-lockup.svg KATHOS_LOGO_LOCKUP)
file(READ ${kathos_logo_dir}/kathos-mark.svg KATHOS_LOGO_MARK)
configure_file(common/LogoData.h.in ${CMAKE_CURRENT_BINARY_DIR}/generated/kathos/render/LogoData.h @ONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    ${kathos_logo_dir}/kathos-lockup.svg ${kathos_logo_dir}/kathos-mark.svg)

add_library(kathos-render-common INTERFACE)
target_sources(kathos-render-common INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/common/mac/Canvas.mm
    ${CMAKE_CURRENT_SOURCE_DIR}/common/src/AnimatedView.mm
    ${CMAKE_CURRENT_SOURCE_DIR}/common/src/EditorRootView.mm
    ${CMAKE_CURRENT_SOURCE_DIR}/common/src/Logo.mm
    ${CMAKE_CURRENT_SOURCE_DIR}/common/src/Menus.mm
    ${CMAKE_CURRENT_SOURCE_DIR}/common/src/Notices.mm
    ${CMAKE_CURRENT_SOURCE_DIR}/common/src/SettingsPanel.mm
    ${CMAKE_CURRENT_SOURCE_DIR}/common/src/SettingsWindow.mm
)
target_include_directories(kathos-render-common INTERFACE common/include ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(kathos-render-common INTERFACE kathos-core "-framework Cocoa" "-framework QuartzCore")

add_library(kathos-render-scope INTERFACE)
target_sources(kathos-render-scope INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/scope/src/ScopePicture.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/scope/src/ScopeView.mm
    ${CMAKE_CURRENT_SOURCE_DIR}/scope/src/PhosphorGpu.mm
)
target_include_directories(kathos-render-scope INTERFACE scope/include)
target_link_libraries(kathos-render-scope INTERFACE kathos-render-common kathos-core "-framework Metal")

add_library(kathos-render-spectrum INTERFACE)
target_sources(kathos-render-spectrum INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/spectrum/src/SpectrumLevels.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/spectrum/src/SpectrumPicture.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/spectrum/src/SpectrumView.mm
    ${CMAKE_CURRENT_SOURCE_DIR}/spectrum/src/SpectrumGpu.mm
)
target_include_directories(kathos-render-spectrum INTERFACE spectrum/include)
target_link_libraries(kathos-render-spectrum INTERFACE kathos-render-common kathos-core "-framework Metal")

add_library(kathos-render-meter INTERFACE)
target_sources(kathos-render-meter INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/meter/src/MeterPicture.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/meter/src/MeterView.mm
)
target_include_directories(kathos-render-meter INTERFACE meter/include)
target_link_libraries(kathos-render-meter INTERFACE kathos-render-common kathos-core)

add_library(kathos-render-suite INTERFACE)
target_sources(kathos-render-suite INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/suite/src/SuiteView.mm
)
target_include_directories(kathos-render-suite INTERFACE suite/include)
target_link_libraries(kathos-render-suite INTERFACE kathos-render-common kathos-core)

add_library(kathos-render-spectrogram INTERFACE)
target_sources(kathos-render-spectrogram INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/spectrogram/src/SpectrogramPicture.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/spectrogram/src/SpectrogramStrip.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/spectrogram/src/SpectrogramView.mm
)
target_include_directories(kathos-render-spectrogram INTERFACE spectrogram/include)
target_link_libraries(kathos-render-spectrogram INTERFACE kathos-render-common kathos-core)

add_library(kathos-render-tuner INTERFACE)
target_sources(kathos-render-tuner INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/tuner/src/TunerPicture.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tuner/src/TunerView.mm
)
target_include_directories(kathos-render-tuner INTERFACE tuner/include)
target_link_libraries(kathos-render-tuner INTERFACE kathos-render-common kathos-core)

add_library(kathos-render-compass INTERFACE)
target_sources(kathos-render-compass INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/compass/src/CompassPicture.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/compass/src/CompassView.mm
)
target_include_directories(kathos-render-compass INTERFACE compass/include)
target_link_libraries(kathos-render-compass INTERFACE kathos-render-common kathos-core)
