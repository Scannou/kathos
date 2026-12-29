# The pictures, which are plain C++ drawn through Canvas.h, and on the Mac the
# AppKit views round them.

# The brand logo's outline SVGs, embedded as strings (LogoData.h).
set(kathos_logo_dir ${PROJECT_SOURCE_DIR}/assets/brand/kathos-logo/outline)
file(READ ${kathos_logo_dir}/kathos-lockup.svg KATHOS_LOGO_LOCKUP)
file(READ ${kathos_logo_dir}/kathos-mark.svg KATHOS_LOGO_MARK)
# In pieces: Microsoft's compiler takes 16 KB in one.
foreach(logo KATHOS_LOGO_LOCKUP KATHOS_LOGO_MARK)
    string(REPLACE "Z" "Z)kathossvg\" R\"kathossvg(" ${logo} "${${logo}}")
endforeach()
configure_file(common/LogoData.h.in ${CMAKE_CURRENT_BINARY_DIR}/generated/kathos/render/LogoData.h @ONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    ${kathos_logo_dir}/kathos-lockup.svg ${kathos_logo_dir}/kathos-mark.svg)

# Everywhere but in the Mac's plugins: the pictures, with the canvas and the
# editor window of the system that has them.
if (NOT APPLE OR NOT KATHOS_BUILD_PLUGINS)
    add_library(kathos-pictures-portable STATIC
        common/src/CardColumns.cpp
        common/src/Controls.cpp
        common/src/DialogPage.cpp
        common/src/LogoOutline.cpp
        common/src/PresetMenu.cpp
        common/src/SettingsPage.cpp
        common/src/Toolbar.cpp
        compass/src/CompassPicture.cpp
        compass/src/CompassView.cpp
        meter/src/MeterPicture.cpp
        meter/src/MeterView.cpp
        scope/src/PhosphorMarks.cpp
        scope/src/ScopePicture.cpp
        spectrogram/src/SpectrogramPicture.cpp
        spectrogram/src/SpectrogramStrip.cpp
        spectrum/src/SpectrumLevels.cpp
        spectrum/src/SpectrumPicture.cpp
        tuner/src/TunerPicture.cpp
        tuner/src/TunerView.cpp
        waveform/src/WaveformPicture.cpp
        waveform/src/WaveformStrip.cpp
    )
    target_include_directories(kathos-pictures-portable PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
    target_include_directories(kathos-pictures-portable PUBLIC common/include compass/include meter/include
                               scope/include spectrogram/include spectrum/include suite/include tuner/include waveform/include)
    target_link_libraries(kathos-pictures-portable PUBLIC kathos-core PRIVATE kathos-warnings)
    kathos_cxx20(kathos-pictures-portable)
    if (WIN32)
        target_sources(kathos-pictures-portable PRIVATE
            common/win/CachedLayer.cpp
            common/win/Canvas.cpp
            common/win/Dialogs.cpp
            common/win/EditorShell.cpp
            common/win/EditorWindow.cpp
            common/win/FrameClock.cpp
            common/win/GraphicsDevice.cpp
            common/win/PageWindow.cpp
            common/win/PictureView.cpp
            common/win/PopupMenu.cpp
            common/win/SettingsTabs.cpp
            common/win/System.cpp
            common/win/WindowContent.cpp
            common/win/WindowSurface.cpp
            scope/win/PhosphorGpu.cpp
            scope/win/ScopeView.cpp
            spectrogram/win/SpectrogramView.cpp
            spectrum/win/SpectrumView.cpp
            suite/win/SuiteShell.cpp
            waveform/win/WaveformView.cpp
        )
        target_include_directories(kathos-pictures-portable PUBLIC common/win)
        target_link_libraries(kathos-pictures-portable PUBLIC comdlg32 d2d1 d3d11 d3dcompiler dwmapi dwrite dxgi dxguid shell32)
        # What a plugin links (kathos_add_plugin), as on the Mac.
        foreach(part compass meter scope spectrogram spectrum suite tuner waveform)
            add_library(kathos-render-${part} ALIAS kathos-pictures-portable)
        endforeach()
    endif()
    return()
endif()

# INTERFACE libraries carrying their sources: each plugin
# compiles them itself, with its own KATHOS_OBJC_SUFFIX, so the Objective-C class
# names never clash between plugins loaded into one host (see ObjCNames.h).

add_library(kathos-render-common INTERFACE)
target_sources(kathos-render-common INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/common/mac/Canvas.mm
    ${CMAKE_CURRENT_SOURCE_DIR}/common/mac/EditorShell.mm
    ${CMAKE_CURRENT_SOURCE_DIR}/common/mac/PictureView.mm
    ${CMAKE_CURRENT_SOURCE_DIR}/common/mac/TilesView.mm
    ${CMAKE_CURRENT_SOURCE_DIR}/common/src/AnimatedView.mm
    ${CMAKE_CURRENT_SOURCE_DIR}/common/src/CardColumns.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/common/src/EditorRootView.mm
    ${CMAKE_CURRENT_SOURCE_DIR}/common/src/Logo.mm
    ${CMAKE_CURRENT_SOURCE_DIR}/common/src/LogoOutline.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/common/src/Menus.mm
    ${CMAKE_CURRENT_SOURCE_DIR}/common/src/Notices.mm
    ${CMAKE_CURRENT_SOURCE_DIR}/common/src/PresetMenu.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/common/src/SettingsPanel.mm
    ${CMAKE_CURRENT_SOURCE_DIR}/common/src/SettingsWindow.mm
)
target_include_directories(kathos-render-common INTERFACE common/include ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(kathos-render-common INTERFACE kathos-core "-framework Cocoa" "-framework QuartzCore")

add_library(kathos-render-scope INTERFACE)
target_sources(kathos-render-scope INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/scope/src/PhosphorMarks.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/scope/src/ScopePicture.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/scope/mac/ScopeView.mm
    ${CMAKE_CURRENT_SOURCE_DIR}/scope/mac/PhosphorGpu.mm
)
target_include_directories(kathos-render-scope INTERFACE scope/include)
target_link_libraries(kathos-render-scope INTERFACE kathos-render-common kathos-core "-framework Metal")

add_library(kathos-render-spectrum INTERFACE)
target_sources(kathos-render-spectrum INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/spectrum/src/SpectrumLevels.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/spectrum/src/SpectrumPicture.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/spectrum/mac/SpectrumView.mm
    ${CMAKE_CURRENT_SOURCE_DIR}/spectrum/mac/SpectrumGpu.mm
)
target_include_directories(kathos-render-spectrum INTERFACE spectrum/include)
target_link_libraries(kathos-render-spectrum INTERFACE kathos-render-common kathos-core "-framework Metal")

add_library(kathos-render-meter INTERFACE)
target_sources(kathos-render-meter INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/meter/src/MeterPicture.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/meter/src/MeterView.cpp
)
target_include_directories(kathos-render-meter INTERFACE meter/include)
target_link_libraries(kathos-render-meter INTERFACE kathos-render-common kathos-core)

add_library(kathos-render-suite INTERFACE)
target_sources(kathos-render-suite INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/suite/mac/SuiteShell.mm
    ${CMAKE_CURRENT_SOURCE_DIR}/suite/mac/SuiteView.mm
)
target_include_directories(kathos-render-suite INTERFACE suite/include)
target_link_libraries(kathos-render-suite INTERFACE kathos-render-common kathos-core)

add_library(kathos-render-spectrogram INTERFACE)
target_sources(kathos-render-spectrogram INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/spectrogram/src/SpectrogramPicture.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/spectrogram/src/SpectrogramStrip.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/spectrogram/mac/SpectrogramView.mm
)
target_include_directories(kathos-render-spectrogram INTERFACE spectrogram/include)
target_link_libraries(kathos-render-spectrogram INTERFACE kathos-render-common kathos-core)

add_library(kathos-render-tuner INTERFACE)
target_sources(kathos-render-tuner INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/tuner/src/TunerPicture.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tuner/src/TunerView.cpp
)
target_include_directories(kathos-render-tuner INTERFACE tuner/include)
target_link_libraries(kathos-render-tuner INTERFACE kathos-render-common kathos-core)

add_library(kathos-render-compass INTERFACE)
target_sources(kathos-render-compass INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/compass/src/CompassPicture.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/compass/src/CompassView.cpp
)
target_include_directories(kathos-render-compass INTERFACE compass/include)
target_link_libraries(kathos-render-compass INTERFACE kathos-render-common kathos-core)

add_library(kathos-render-waveform INTERFACE)
target_sources(kathos-render-waveform INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/waveform/src/WaveformPicture.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/waveform/src/WaveformStrip.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/waveform/mac/WaveformView.mm
)
target_include_directories(kathos-render-waveform INTERFACE waveform/include)
target_link_libraries(kathos-render-waveform INTERFACE kathos-render-common kathos-core)
