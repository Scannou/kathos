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

TEST_CASE("every theme applies to all four panels and reads back") {
    for (int theme = 1; theme < suite::kThemeCount; ++theme) {
        CAPTURE(theme);
        spectrum::SpectrumSettings sp;
        scope::ScopeSettings sc;
        spectrogram::SpectrogramSettings sg;
        meter::MeterSettings me;
        suite::applyTheme(theme, sp, sc, sg, me);
        CHECK(sp.theme == theme);
        CHECK(scope::themeMatching(sc) == theme);
        CHECK(meter::themeMatching(me) == theme);
        CHECK(sg.colormap == suite::spectrogramMap(theme));
        CHECK(suite::sharedTheme(sp, sc, sg, me) == theme);
        // The panels name it alike.
        CHECK(std::string(scope::kThemes[theme].name) == suite::themeName(theme));
        CHECK(std::string(meter::kMeterThemes[theme].name) == suite::themeName(theme));
    }
}

TEST_CASE("panels on different themes share none") {
    spectrum::SpectrumSettings sp;
    scope::ScopeSettings sc;
    spectrogram::SpectrogramSettings sg;
    meter::MeterSettings me;
    // The single plugins' defaults: P7 blue, Classic (Green), Inferno, Classic (Green).
    CHECK(suite::sharedTheme(sp, sc, sg, me) == 0);

    suite::applyTheme(12, sp, sc, sg, me);   // P3 amber
    REQUIRE(suite::sharedTheme(sp, sc, sg, me) == 12);
    scope::applyTheme(sc, 14);
    CHECK(suite::sharedTheme(sp, sc, sg, me) == 0);
}

TEST_CASE("Custom and out-of-range themes change nothing") {
    spectrum::SpectrumSettings sp;
    scope::ScopeSettings sc;
    spectrogram::SpectrogramSettings sg;
    meter::MeterSettings me;
    suite::applyTheme(0, sp, sc, sg, me);
    suite::applyTheme(suite::kThemeCount, sp, sc, sg, me);
    CHECK(sp.theme == spectrum::SpectrumSettings().theme);
    CHECK(sg.colormap == spectrogram::SpectrogramSettings().colormap);
    CHECK(std::string(suite::themeName(12)) == "P3 amber");
    CHECK(std::string(suite::themeName(11)) == "P31 green");
}
