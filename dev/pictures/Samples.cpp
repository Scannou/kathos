//
//  Samples.cpp
//  kathos-pictures
//

#include "Samples.h"

#include "Data.h"

#include <kathos/render/ColourMix.h>
#include <kathos/render/CompassPicture.h>
#include <kathos/render/DialogPage.h>
#include <kathos/render/MeterPicture.h>
#include <kathos/render/ScopePicture.h>
#include <kathos/render/SettingsPage.h>
#include <kathos/render/SpectrogramPicture.h>
#include <kathos/render/SpectrumPicture.h>
#include <kathos/render/Toolbar.h>
#include <kathos/render/TunerPicture.h>
#include <kathos/render/WaveformPicture.h>

#include <kathos/meter/MeterSettings.h>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <vector>

namespace pictures {

namespace ui = kathos::ui;
using ui::Canvas;
using ui::Size;

namespace {

using Take = std::function<void(const Sample& sample)>;

// A page's window that does nothing.
struct NoHost final : ui::PageHost {
    void redraw() override {}
    void showMenu(const ui::Menu&, const ui::Rect&) override {}
    void editText(const ui::Rect&, const std::string&, bool, std::function<void(const std::string&, Edit)>) override {}
    void pickColour(uint32_t, std::function<void(uint32_t)>) override {}
    void openLink(const std::string&) override {}
    void close() override {}
};

// A settings page with every kind of row, some of them not enabled.
ui::Form everyRow() {
    static uint32_t light = 0xFFC46200, dark = 0xFFFFB000, floor = 0xFF204080;
    ui::Form f;
    f.push_back(ui::section("Wheel"));
    f.push_back(ui::popup("Order", {{"Chromatic (C, C♯, D ...)", 0}, {"Circle of fifths", 1}}, [] { return 0; }, [](int) {},
                          "Chromatic puts neighbouring semitones side by side. The circle of fifths puts notes a fifth apart "
                          "side by side, so a chord or a key makes one compact shape."));
    f.push_back(ui::checkbox("Chord shape", [] { return true; }, [](bool) {}, "A shape through the tips of the spokes."));
    f.push_back(ui::checkbox("Hold peaks until clicked", [] { return false; }, [](bool) {}));
    f.push_back(ui::section("Analysis"));
    f.push_back(ui::slider("Release", 50, 2000, [] { return 600; }, [](double) {}, [](double) { return std::string("600 ms"); },
                           "How slowly a note's spoke falls once it stops. Spokes rise at once."));
    f.push_back(ui::slider("Threshold", -90, 0, [] { return -42; }, [](double) {}, [](double) { return std::string("−42 dBFS"); }));
    f.back().enabled = [] { return false; };
    f.push_back(ui::number("Lowest frequency (Hz)", 10, 1000, [] { return 20; }, [](int) {}, "Where the axis starts."));
    f.push_back(ui::button("Reset", [] {}));
    f.push_back(ui::section("Appearance"));
    f.back().lastColumn = true;
    f.push_back(ui::popup("Theme", {{"P3 amber, a name that is much too long for its box", 0}}, [] { return 0; }, [](int) {}));
    f.push_back(ui::colorPair("Background", light, dark));
    f.push_back(ui::colorPair("Loudest note", dark, light));
    f.push_back(ui::color("Floor color", floor));
    return f;
}

void pages(const Take& take) {
    NoHost host;
    for (const bool dark : {true, false}) {
        const std::string suffix = dark ? "" : "-light";
        ui::SettingsPage page(host, "Compass", "0.3.4");
        page.presetMenu = [] { return ui::Menu{}; };
        page.setBrand(0xFFC46200, 0xFFFFB000);
        page.setForm(everyRow());
        for (const Size size : {Size{980, 400}, Size{360, 420}}) {
            page.setSize(size);
            take({(size.w > 500 ? "page-settings" : "page-settings-narrow") + suffix, size, false, [&](Canvas& c) { page.draw(c, dark); }});
        }
        const ui::Colour brand(dark ? 0xFFFFB000u : 0xFFC46200u);
        const std::pair<const char*, ui::Dialog> dialogs[] = {
            {"about", {"Kathos Compass", "Version 0.3.4, built 2026-12-27 18:00\nThe twelve notes on a wheel: how loud each is and "
                       "how far off pitch\n\nCopyright © 2026 Scannou. MIT License.", {"OK", "Support on Ko-fi"}, 0, true, "https://github.com/Scannou/kathos"}},
            {"name", {"Save Preset", "Saves the current settings under this name.", {"Save", "Cancel"}, 1, false, "", true}},
            {"confirm", {"Delete “My preset”?", "This cannot be undone.", {"Delete", "Cancel"}, 1}},
        };
        for (const auto& [name, dialog] : dialogs) {
            const Size size = ui::DialogPage::fittingSize(dialog);
            ui::DialogPage shown(host, dialog, brand, nullptr);
            shown.setSize(size);
            take({std::string("page-") + name + suffix, size, false, [&](Canvas& c) { shown.draw(c, dark); }});
        }
        page.setTabs({{"General", "Analyzer", "Vectorscope", "Meter"}, 1, [](size_t) {}});
        page.setSize({700, 300});
        take({"page-settings-tabs" + suffix, {700, 300}, false, [&](Canvas& c) { page.draw(c, dark); }});
        take({"toolbar-panel" + suffix, {170, 46}, false, [&](Canvas& c) {
            c.fillRect({0, 0, 170, 46}, dark ? 0xFF100C04u : 0xFFF7F2E7u);
            ui::Toolbar bar;
            bar.setPanel(true, true);
            bar.place({170, 46}, ui::Toolbar::kInset);
            bar.draw(c, ui::PageColours(dark, brand), false, ui::Toolbar::Button::Move);
        }});
        take({"toolbar" + suffix, {180, 46}, false, [&](Canvas& c) {
            const ui::PageColours colours(dark, brand);
            c.fillRect({0, 0, 180, 46}, dark ? 0xFF100C04u : 0xFFF7F2E7u);
            ui::Toolbar bar;
            bar.place({180, 46}, ui::Toolbar::kInset);
            bar.draw(c, colours, false, ui::Toolbar::Button::Settings);
            bar.place({180, 46}, 100);
            bar.draw(c, colours, true, std::nullopt);
        }});
    }
}

// Everything the canvas can do, a kind to a row.
void shapes(const Take& take) {
    take({"canvas-shapes", {420, 330}, false, [](Canvas& c) {
        const ui::Colour amber{0xFFFFB000u}, blue{0xFF4DA3F0u}, white{0xFFFFFFFFu};
        c.clear({0, 0, 420, 330}, 0xFF101214u);
        // Lines: widths, caps, dashes, on and between pixels.
        c.moveTo({10, 10.5}); c.lineTo({130, 10.5}); c.stroke({amber});
        c.moveTo({10, 20}); c.lineTo({130, 20}); c.stroke({amber});
        c.moveTo({14, 32}); c.lineTo({126, 32}); c.stroke({blue, 6.0, ui::Cap::Round});
        c.moveTo({14, 44}); c.lineTo({126, 44}); c.stroke({blue, 6.0});
        c.moveTo({10, 56.5}); c.lineTo({130, 56.5}); c.stroke({white, 1.0, ui::Cap::Butt, ui::Join::Miter, 3, 3});
        c.moveTo({10, 66}); c.lineTo({130, 66}); c.stroke({white, 1.3, ui::Cap::Round, ui::Join::Round, 3, 3});
        // Joins, a curve, an arc.
        c.moveTo({150, 60}); c.lineTo({170, 15}); c.lineTo({190, 60}); c.stroke({amber, 5.0});
        c.moveTo({205, 60}); c.lineTo({225, 15}); c.lineTo({245, 60}); c.stroke({amber, 5.0, ui::Cap::Butt, ui::Join::Round});
        c.moveTo({260, 60}); c.curveTo({280, 0}, {300, 80}, {320, 20}); c.stroke({blue, 2.0});
        c.addArc({370, 40}, 24, -2.35, 2.98); c.stroke({white, 2.0, ui::Cap::Round});
        // Fills: rectangles, a rounded one, an ellipse, a circle, both at once.
        const ui::Rect rects[] = {{10, 80, 20, 40}, {34, 80, 20, 40}, {58.5, 80.5, 20, 40}};
        c.fillRects(rects, 3, {0xFFFFB000u, 0.6});
        c.addRoundedRect({95, 80, 60, 40}, 8); c.fill(blue);
        c.fillEllipse({170, 80, 60, 40}, {0xFFFFFFFFu, 0.4});
        c.strokeCircle({265, 100}, 19, {amber, 1.75});
        c.moveTo({300, 120}); c.lineTo({330, 80}); c.lineTo({360, 120}); c.closePath();
        c.fillAndStroke({0xFF4DA3F0u, 0.3}, {blue, 2.0});
        // Replace, alpha too: a hole.
        c.clear({380, 85, 25, 30}, {0xFF000000u, 0.0});
        // Gradients: only between their ends, in a clip, round, many colours.
        {
            const Canvas::Scope scope(c);
            c.clip({10, 135, 90, 50});
            c.linearGradient({30, 0}, {80, 0}, amber, blue);
        }
        {
            const Canvas::Scope scope(c);
            c.addRoundedRect({115, 135, 90, 50}, 14);
            c.clip();
            c.radialGradient({160, 170}, 40, white, 0xFF26282Bu);
            // A clip within a clip.
            const Canvas::Scope inner(c);
            c.clip({115, 170, 40, 15});
            c.fillRect({0, 0, 420, 330}, {0xFFFF453Au, 0.7});
        }
        {
            const Canvas::Scope scope(c);
            const ui::Rect stripes[] = {{220, 135, 90, 8}, {220, 148, 90, 8}, {220, 161, 90, 8}, {220, 174, 90, 8}};
            c.clip(stripes, 4);
            c.linearGradient({220, 0}, {310, 0}, {{0.0, 0xFFFF453Au}, {0.3, 0xFFFFB000u}, {0.6, 0xFF4CD964u}, {1.0, {0xFF4DA3F0u, 0.2}}});
        }
        // Shadows: under a shape, a line and nothing after the scope.
        c.fillRect({320, 135, 90, 50}, 0xFFFFF3CFu);
        {
            const Canvas::Scope scope(c);
            c.setShadow({3, 4, 4, {0xFF000000u, 0.6}});
            c.moveTo({330, 178}); c.lineTo({360, 142}); c.stroke({0xFF161412u, 2.0, ui::Cap::Round});
            c.setShadow({0, 0, 14, {0xFFFF3B20u}});
            c.fillEllipse({376, 152, 12, 12}, 0xFFFF4A2Eu);
        }
        c.fillEllipse({395, 165, 8, 8}, 0xFF5A1C14u);
        // Text: weights, digits, tracking, letters outside Latin, a raised piece.
        double x = 10;
        for (ui::Weight weight : {ui::Weight::Regular, ui::Weight::Medium, ui::Weight::Semibold, ui::Weight::Bold}) {
            const ui::Font font{15, weight};
            c.drawText("Kathos 0.3", {x, 195}, font, white);
            x += Canvas::textSize("Kathos 0.3", font).w + 14;
        }
        ui::Font mono{13};
        mono.monospaced = true;
        c.drawText("−21.6 dB  12k5", {10, 222}, mono, amber);
        ui::Font label{9, ui::Weight::Semibold, true};
        label.tracking = 0.72;
        c.drawText("LOUDNESS · LUFS — +0.1¢ 111.8", {150, 224}, label, white);
        const std::vector<ui::TextRun> note{{"F", {40, ui::Weight::Semibold}, amber},
                                            {"♯", {18, ui::Weight::Semibold}, amber, 15.2},
                                            {"3", {18, ui::Weight::Semibold}, amber},
                                            {"  Bm7♭5  D♯", {18}, blue}};
        const Size size = Canvas::textSize(note);
        c.fillRect({10, 250, size.w, size.h}, {0xFFFFFFFFu, 0.12});
        c.drawText(note, {10, 250});
    }});
}

void compass(const Take& take) {
    using namespace kathos::compass;
    const auto add = [&](const char* name, Size size, bool dark, const std::vector<CompassNote>& notes, CompassSettings settings) {
        settings.focus = static_cast<int>(Focus::Off);
        CompassEngine engine;
        engine.configure(engineSettings(settings), kSampleRate);
        play(engine, notes, 1.5);
        const CompassPicture picture{size, settings, dark ? settings.dark : settings.light};
        take({name, size, false, [&](Canvas& c) {
            drawStill(c, picture);
            drawLive(c, picture, engine);
        }});
    };
    CompassSettings settings;
    add("compass-am7", {420, 460}, true, {{57.03, 0.12}, {60.12, 0.1}, {63.95, 0.08}, {67.0, 0.05}}, settings);
    settings.order = 1;
    settings.accidentals = 1;
    add("compass-bm7b5-light", {420, 460}, false, {{47.0, 0.1}, {62.0, 0.1}, {65.0, 0.1}, {69.0, 0.1}}, settings);
}

void meter(const Take& take) {
    using namespace kathos::meter;
    const auto add = [&](const char* name, Size size, bool dark, const Snapshot& readings, const MeterSettings& settings) {
        const DisplaySettings display = displaySettings(settings, dark);
        MeterPicture picture;
        take({name, size, false, [&](Canvas& c) {
            for (Pass pass : {Pass::Static, Pass::Live, Pass::Overlay}) picture.draw(c, size, display, readings, pass);
        }});
    };
    MeterSettings settings;
    settings.showElapsed = true;
    add("meter-bars", {300, 480}, true, musicReadings(), settings);
    add("meter-over-light", {1000, 330}, false, overReadings(), settings);
    settings.style = static_cast<int>(MeterStyle::Analog);
    settings.needleLayout = static_cast<int>(NeedleLayout::Single);
    add("meter-vintage", {500, 340}, true, musicReadings(), settings);
    settings.needleLayout = static_cast<int>(NeedleLayout::Pair);
    settings.face = static_cast<int>(FaceStyle::Dark);
    add("meter-dark-over", {700, 260}, true, overReadings(), settings);
}

void tuner(const Take& take) {
    using namespace kathos::tuner;
    const auto add = [&](const char* name, Size size, bool dark, const TunerSound& sound, const TunerSettings& settings) {
        const auto engine = play(sound);
        TunerPicture picture;
        picture.update(settings, *engine);
        const TunerPicture::Frame frame{size, settings, dark ? settings.dark : settings.light, std::nullopt};
        take({name, size, false, [&](Canvas& c) {
            picture.drawStill(c, frame);
            picture.drawLive(c, frame, *engine, {});
        }});
    };
    add("tuner-tune", {420, 460}, true, tunerTune(), {});
    TunerSettings beside;
    beside.historySide = static_cast<int>(HistorySide::Right);
    add("tuner-past-sharp-light", {820, 300}, false, {{57, 0.8, 0, 0}, {57, 0.6, 0, 62}, {57, 1.5, 62, 62}}, beside);
}

void scope(const Take& take) {
    using namespace kathos::scope;
    const auto add = [&](const char* name, Size size, bool dark, const ScopeSettings& settings) {
        const auto layout = layoutFor(size, settings);
        const ScopePicture picture{settings, dark ? settings.dark : settings.light, layout};
        CorrelationBars bars;
        bars.configure(settings);
        const float from[] = {0.9f, 0.3f, -0.1f}, to[] = {0.95f, -0.45f, 0.35f};
        for (const float* readings : {from, to}) {
            for (int row = 0; row < CorrelationBars::kRows; ++row) bars.setTarget(row, readings[row], false);
            for (int i = 0; i < (readings == from ? 30 : 5); ++i) bars.advance(1.0 / 60.0);
        }
        take({name, size, true, [&](Canvas& c) {
            drawStill(c, size, picture);
            bars.draw(c, picture, 0xFFFF4245u);
        }});
    };
    ScopeSettings settings;
    settings.gridOpacity = 60;
    add("scope-default", {420, 460}, true, settings);
    settings.style = ScopeStyleLissajous;
    settings.meterPosition = kathos::scope_layout::MeterLeft;
    settings.textSize = 12;
    add("scope-left-light", {620, 400}, false, settings);
}

void spectrum(const Take& take) {
    using namespace kathos::spectrum;
    const auto add = [&](const char* name, Size size, bool dark, const SpectrumSettings& settings, std::optional<ui::Point> mouse) {
        SpectrumPicture picture;
        picture.setSize(size);
        picture.setAppearance(dark, {0xFF808080u});
        picture.applySettings(settings);
        const size_t n = static_cast<size_t>(settings.viewSizedBars() ? picture.autoBarCount() : settings.barCount);
        const std::vector<float> bars = spectrumLevels(n, 0.9);
        std::vector<float> shadow = spectrumLevels(n, 0.0), peaks = spectrumLevels(n, 0.4);
        for (size_t i = 0; i < n; ++i) {
            shadow[i] = std::max(shadow[i], bars[i]);
            peaks[i] = std::max(peaks[i], bars[i]);
        }
        picture.setLevels(bars.data(), shadow.data(), peaks.data(), nullptr, n);
        picture.setMouse(mouse);
        take({name, size, true, [&](Canvas& c) {
            picture.drawStill(c);
            picture.drawLevels(c, 1.0, 1.0);
            picture.drawOverlay(c, {}, 1.0);
        }});
    };
    SpectrumSettings settings;
    settings.autoGain = true;
    add("spectrum-default", {600, 360}, true, settings, ui::Point{250, 180});
    settings.autoGain = false;
    settings.curveStyle = CurveStyleFilled;
    add("spectrum-filled-light", {600, 360}, false, settings, std::nullopt);
    settings.drawMode = DrawModeBars;
    settings.barCount = 48;
    settings.ledSegments = true;
    add("spectrum-led", {700, 360}, true, settings, std::nullopt);
}

void spectrogram(const Take& take) {
    using namespace kathos::spectrogram;
    const auto add = [&](const char* name, Size size, bool dark, const SpectrogramSettings& settings, ui::Point probe) {
        SpectrogramPicture picture;
        picture.setAppearance(dark);
        picture.applySettings(settings);
        picture.setSize(size);
        picture.layout();
        picture.setProbe(probe);
        // The scrolling strip is the system's: silence stands in for it.
        take({name, size, true, [&](Canvas& c) {
            c.clear({0, 0, size.w, size.h}, picture.background());
            c.fillRect(picture.plot(), picture.lut()[0]);
            picture.drawOverlay(c, {});
        }});
    };
    SpectrogramSettings settings;
    add("spectrogram-default", {600, 360}, true, settings, {240, 180});
    applyColormap(settings, kFirstThemeMap);
    settings.orientation = OrientationHorizontal;
    settings.freqLabelsInside = true;
    add("spectrogram-inside-light", {500, 420}, false, settings, {350, 126});
}

void waveform(const Take& take) {
    using namespace kathos::waveform;
    const auto add = [&](const char* name, Size size, bool dark, const WaveformSettings& settings, ui::Point probe) {
        WaveformPicture picture;
        picture.setAppearance(dark);
        picture.applySettings(settings);
        picture.setSize(size, 1.0);
        picture.layout();
        picture.setProbe(probe);
        WaveformEngine engine;
        engine.configure(engineSettings(settings), kSampleRate);
        WaveformStrip strip;
        for (const Column& column : waveColumns(engine, 700, 400)) strip.append(column);
        // The scrolling tiles are the system's: the background stands in for
        // them.
        take({name, size, false, [&](Canvas& c) {
            c.clear({0, 0, size.w, size.h}, picture.background());
            picture.drawOverlay(c, strip, 0.0, {});
        }});
    };
    WaveformSettings settings;
    add("waveform-default", {600, 260}, true, settings, {240, 90});
    applyTheme(settings, 11);
    settings.levelScale = ScaleDecibels;
    settings.channels = ChannelsMid;
    add("waveform-decibels-light", {500, 200}, false, settings, {420, 60});
}

} // namespace

void samples(const Take& take) {
    shapes(take);
    pages(take);
    compass(take);
    meter(take);
    tuner(take);
    scope(take);
    spectrum(take);
    spectrogram(take);
    waveform(take);
}

} // namespace pictures
