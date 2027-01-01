# Plain C++20. The only platform code is the vDSP FFT backend, which sits
# behind kathos::spectrum::RealFft next to the portable pffft one, and where
# presets are kept (src/PresetFiles.h).

# pffft (BSD-style FFTPACK license): just the single-precision transform,
# not the library's own CMake project with its benchmarks and extras.
add_library(kathos-pffft STATIC
    ${PROJECT_SOURCE_DIR}/libs/pffft/src/pffft.c
    ${PROJECT_SOURCE_DIR}/libs/pffft/src/pffft_common.c
)
target_include_directories(kathos-pffft PUBLIC ${PROJECT_SOURCE_DIR}/libs/pffft/include/pffft)
# NEON is opt-in upstream; SSE is picked up automatically on x86_64.
target_compile_definitions(kathos-pffft PUBLIC PFFFT_STATIC_DEFINE PRIVATE PFFFT_ENABLE_NEON _USE_MATH_DEFINES)
target_compile_options(kathos-pffft PRIVATE -w)

add_library(kathos-core STATIC
    src/AudioRing.cpp
    src/AutoTop.cpp
    src/SongTimeline.cpp
    src/PresetStore.cpp
    src/StateCodec.cpp
    src/compass/Chords.cpp
    src/compass/CompassEngine.cpp
    src/meter/Detectors.cpp
    src/meter/Loudness.cpp
    src/meter/MeterEngine.cpp
    src/meter/MeterLayout.cpp
    src/meter/MeterScale.cpp
    src/meter/TruePeak.cpp
    src/pitch/PitchDetector.cpp
    src/scope/PhosphorBuffer.cpp
    src/scope/StereoAnalysis.cpp
    src/spectrogram/SpectrogramEngine.cpp
    src/spectrum/BandMap.cpp
    src/spectrum/Decimator.cpp
    src/spectrum/Fft.cpp
    src/spectrum/SpectrumAnalyzer.cpp
    src/spectrum/Stft.cpp
    src/suite/SuiteDividers.cpp
    src/suite/SuiteLayout.cpp
    src/tuner/BassLine.cpp
    src/tuner/TunerEngine.cpp
    src/waveform/WaveformEngine.cpp
)
target_include_directories(kathos-core PUBLIC include)
target_link_libraries(kathos-core PRIVATE kathos-pffft kathos-warnings)
if (APPLE)
    target_link_libraries(kathos-core PUBLIC "-framework Accelerate")
endif()
target_sources(kathos-core PRIVATE src/$<IF:$<BOOL:${WIN32}>,win,posix>/PresetFiles.cpp)
kathos_cxx20(kathos-core)

if (KATHOS_BUILD_TESTS)
    add_subdirectory(tests)
endif()
