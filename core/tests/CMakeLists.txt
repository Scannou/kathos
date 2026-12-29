add_executable(kathos-core-tests
    main.cpp
    AudioRingTests.cpp
    AutoTopTests.cpp
    PassThroughTests.cpp
    PresetStoreTests.cpp
    StateCodecTests.cpp
    compass/CompassTests.cpp
    meter/DetectorsTests.cpp
    meter/LoudnessTests.cpp
    meter/MeterEngineTests.cpp
    meter/MeterLayoutTests.cpp
    meter/MeterScaleTests.cpp
    meter/MeterSettingsTests.cpp
    meter/TruePeakTests.cpp
    pitch/PitchTests.cpp
    scope/PhosphorBufferTests.cpp
    scope/ScopeLayoutTests.cpp
    scope/ScopeSettingsTests.cpp
    scope/StereoAnalysisTests.cpp
    spectrogram/ColumnPacerTests.cpp
    spectrogram/SpectrogramClockTests.cpp
    spectrogram/SpectrogramColormapsTests.cpp
    spectrogram/SpectrogramEngineTests.cpp
    spectrogram/SpectrogramSettingsTests.cpp
    spectrum/BandMapTests.cpp
    spectrum/DecimatorTests.cpp
    spectrum/FftTests.cpp
    spectrum/SpectrumAnalyzerTests.cpp
    spectrum/StftTests.cpp
    suite/SuiteLayoutTests.cpp
    suite/SuiteThemeTests.cpp
    tuner/TunerTests.cpp
)
target_link_libraries(kathos-core-tests PRIVATE kathos-core doctest::doctest kathos-warnings)
kathos_cxx20(kathos-core-tests)

add_test(NAME kathos-core-tests COMMAND kathos-core-tests)
