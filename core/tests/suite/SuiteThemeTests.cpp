//
//  SuiteThemeTests.cpp
//  kathos-core-tests
//
//  Unit tests for Kathos Suite's shared theme: every panel takes the same
//  theme, and the theme they share is read back.
//

#include <kathos/suite/SuiteTheme.h>

#include <doctest/doctest.h>

#include <string>

using namespace kathos;

TEST_CASE("every theme applies to every panel and reads back") {
    for (int theme = 1; theme < suite::kThemeCount; ++theme) {
        CAPTURE(theme);
        spectrum::SpectrumSettings sp;
        scope::ScopeSettings sc;
        spectrogram::SpectrogramSettings sg;
        meter::MeterSettings me;
        tuner::TunerSettings tu;
        compass::CompassSettings co;
        waveform::WaveformSettings wa;
        suite::applyTheme(theme, sp, sc, sg, me, tu, co, wa);
        CHECK(sp.theme == theme);
        CHECK(scope::themeMatching(sc) == theme);
        CHECK(meter::themeMatching(me) == theme);
        CHECK(tuner::themeMatching(tu) == theme);
        CHECK(compass::themeMatching(co) == theme);
        CHECK(waveform::themeMatching(wa) == theme);
        CHECK(sg.colormap == suite::spectrogramMap(theme));
        CHECK(suite::sharedTheme(sp, sc, sg, me, tu, co, wa) == theme);
        // The panels name it alike.
        CHECK(std::string(scope::kThemes[theme].name) == suite::themeName(theme));
        CHECK(std::string(meter::kMeterThemes[theme].name) == suite::themeName(theme));
        CHECK(std::string(tuner::tunerThemes()[theme].name) == suite::themeName(theme));
        CHECK(std::string(compass::compassThemes()[theme].name) == suite::themeName(theme));
        CHECK(std::string(waveform::waveformThemes()[theme].name) == suite::themeName(theme));
    }
}

// The panels keep their settings sanitized. A theme past an old limit there
// read as Custom afterwards.
TEST_CASE("a theme survives sanitizing in every panel") {
    for (int theme = 1; theme < suite::kThemeCount; ++theme) {
        CAPTURE(theme);
        spectrum::SpectrumSettings sp;
        scope::ScopeSettings sc;
        spectrogram::SpectrogramSettings sg;
        meter::MeterSettings me;
        tuner::TunerSettings tu;
        compass::CompassSettings co;
        waveform::WaveformSettings wa;
        suite::applyTheme(theme, sp, sc, sg, me, tu, co, wa);
        CHECK(sp.sanitized().theme == theme);
        CHECK(sc.sanitized().theme == theme);
        CHECK(suite::sharedTheme(sp.sanitized(), sc.sanitized(), sg.sanitized(), me.sanitized(), tu.sanitized(),
                                 co.sanitized(), wa.sanitized()) == theme);
    }
}

TEST_CASE("panels on different themes share none") {
    spectrum::SpectrumSettings sp;
    scope::ScopeSettings sc;
    spectrogram::SpectrogramSettings sg;
    meter::MeterSettings me;
    tuner::TunerSettings tu;
    compass::CompassSettings co;
    waveform::WaveformSettings wa;
    // The single plugins' defaults: P7 blue, Classic (Green), Inferno, Classic (Green).
    CHECK(suite::sharedTheme(sp, sc, sg, me, tu, co, wa) == 0);

    suite::applyTheme(12, sp, sc, sg, me, tu, co, wa);   // P3 amber
    REQUIRE(suite::sharedTheme(sp, sc, sg, me, tu, co, wa) == 12);
    scope::applyTheme(sc, 14);
    CHECK(suite::sharedTheme(sp, sc, sg, me, tu, co, wa) == 0);

    // The tuner on another theme: the four analyzers still share theirs.
    suite::applyTheme(12, sp, sc, sg, me, tu, co, wa);
    tuner::applyTheme(tu, 9);
    CHECK(suite::sharedTheme(sp, sc, sg, me, tu, co, wa) == 0);
    CHECK(suite::sharedTheme(sp, sc, sg, me) == 12);
}

TEST_CASE("Custom and out-of-range themes change nothing") {
    spectrum::SpectrumSettings sp;
    scope::ScopeSettings sc;
    spectrogram::SpectrogramSettings sg;
    meter::MeterSettings me;
    tuner::TunerSettings tu;
    compass::CompassSettings co;
    waveform::WaveformSettings wa;
    suite::applyTheme(0, sp, sc, sg, me, tu, co, wa);
    suite::applyTheme(suite::kThemeCount, sp, sc, sg, me, tu, co, wa);
    CHECK(sp.theme == spectrum::SpectrumSettings().theme);
    CHECK(sg.colormap == spectrogram::SpectrogramSettings().colormap);
    CHECK(std::string(suite::themeName(12)) == "P3 amber");
    CHECK(std::string(suite::themeName(11)) == "P31 green");
}
