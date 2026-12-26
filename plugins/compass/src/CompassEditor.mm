//
//  CompassEditor.mm
//  kathos-compass
//
//  Owns the wheel view and the note engine. On every display frame it feeds
//  the engine the audio received since the previous frame and has the view
//  draw the result. Also describes the settings page, the factory presets
//  and the compass's own right-click items.
//

#include "CompassEditor.h"

#import <kathos/render/CompassView.h>

#include <kathos/compass/CompassEngine.h>
#include <kathos/meter/MeterThemes.h>
#include <kathos/plugin/AnalyzerEditor.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

using namespace kathos::compass;
using kathos::editor::fmt;
using kathos::ui::Form;

// Most frames taken in one display frame; after a longer stall the engine
// resumes at "now".
constexpr size_t kMaxFramesPerTick = 32768;
// A gap in the audio longer than this is a stop: the notes fall from then on.
constexpr double kStallSeconds = 0.3;

std::vector<std::pair<std::string, CompassSettings>> factoryPresets() {
    std::vector<std::pair<std::string, CompassSettings>> out;
    out.emplace_back("Default", CompassSettings{});

    CompassSettings fifths;
    fifths.order = static_cast<int>(Order::CircleOfFifths);
    fifths.outline = true;
    out.emplace_back("Circle of fifths, chord shapes", fifths);

    CompassSettings spokes;
    spokes.outline = false;
    out.emplace_back("Spokes only", spokes);

    CompassSettings bass;
    bass.resolution = static_cast<int>(Resolution::Finest);
    bass.releaseMs = 600;
    out.emplace_back("Bass and low notes", bass);

    CompassSettings fast;
    fast.resolution = static_cast<int>(Resolution::Fast);
    fast.releaseMs = 120;
    out.emplace_back("Fast", fast);

    CompassSettings heard;
    heard.foldHarmonics = false;
    out.emplace_back("Every partial as heard", heard);

    CompassSettings tuning;
    tuning.leanCents = 50;
    tuning.rangeDb = 18;
    out.emplace_back("True-scale lean (50 cents a half slot)", tuning);
    return out;
}

class CompassEditor final : public kathos::editor::StreamEditor<CompassSettings, KathosCompassView> {
public:
    CompassEditor(CompassModule& module, uint32_t width, uint32_t height)
        : StreamEditor(module, width, height, @"Compass",
                       @"The twelve notes on a wheel: how loud each is and how far off pitch", kMaxFramesPerTick) {
        _view.engine = &_engine;
        apply();
    }
    ~CompassEditor() override {
        _view.engine = nullptr;
        close();
    }

private:
    Presets factoryPresets() const override { return ::factoryPresets(); }

    void apply() override {
        applyLook(_settings.light[ColorNotes], _settings.dark[ColorNotes]);
        [_view applySettings:_settings];
        if (_engine.sampleRate() > 0) _engine.update(engineSettings(_settings));
        [_view refresh];
    }

    void addMenuItems(NSMenu* menu) override {
        CompassEditor* editor = this;
        [menu addItem:[NSMenuItem separatorItem]];
        addChoice(menu, @"Chromatic", &CompassSettings::order, static_cast<int>(Order::Chromatic));
        addChoice(menu, @"Circle of Fifths", &CompassSettings::order, static_cast<int>(Order::CircleOfFifths));
        KathosMenuItem* outline = [KathosMenuItem itemWithTitle:@"Chord Shape" handler:^{
            editor->_settings.outline = !editor->_settings.outline;
            editor->editedInView();
        }];
        outline.state = _settings.outline ? NSControlStateValueOn : NSControlStateValueOff;
        [menu addItem:outline];
    }

    Form buildForm() override;

    void advance(double elapsed) override {
        const double sampleRate = _module.sampleRate();
        if (sampleRate > 0 && sampleRate != _engine.sampleRate()) {
            _engine.configure(engineSettings(_settings), sampleRate);
            _reader.skipToNow();
        }
        const size_t frames = sampleRate > 0 ? readAudio() : 0;
        if (frames > 0) {
            _engine.process(_lr.data(), frames);
            _sinceAudio = 0.0;
        } else {
            elapsed = std::clamp(elapsed, 0.0, 1.0);
            _sinceAudio += elapsed;
            if (_sinceAudio > kStallSeconds) _engine.idle(elapsed);
        }

        // Once every note has fallen away there is nothing left to animate.
        const bool settled = _engine.settled();
        if (settled && _settledShown) return;
        _settledShown = settled;
        [_view refresh];
    }

    CompassEngine _engine;
    double _sinceAudio = 0.0;
    bool _settledShown = false;
};

Form CompassEditor::buildForm() {
    using namespace kathos::ui;
    CompassSettings& s = _settings;
    CompassSettings* p = &s;
    Form f;

    f.push_back(section("Wheel"));
    f.push_back(popup("Order",
                      {{"Chromatic (C, C♯, D ...)", static_cast<int>(Order::Chromatic)},
                       {"Circle of fifths (C, G, D ...)", static_cast<int>(Order::CircleOfFifths)}},
                      [p] { return p->order; }, [p](int v) { p->order = v; },
                      "Chromatic puts neighbouring semitones side by side. The circle of fifths puts notes a fifth "
                      "apart side by side, so a chord or a key makes one compact shape."));
    f.push_back(popup("Centre",
                      {{"Chord name", static_cast<int>(Centre::Chord)},
                       {"Loudest note", static_cast<int>(Centre::LoudestNote)},
                       {"Nothing", static_cast<int>(Centre::Nothing)}},
                      [p] { return p->centre; }, [p](int v) { p->centre = v; },
                      "Chord name: the chord the notes spell (Am7, C/E when E is in the bass), its notes' names lit "
                      "round the rim; without a clear chord, the loudest note, dimmed. Loudest note: that note and "
                      "its cents."));
    f.push_back(checkbox("Chord shape", [p] { return p->outline; }, [p](bool v) { p->outline = v; },
                         "A shape through the tips of the spokes."));
    f.push_back(popup("Lean",
                      {{"Off", 0}, {"True scale: 50 cents tilt half a slot", 50},
                       {"Magnified: 20 cents tilt half a slot", 20}},
                      [p] { return p->leanCents; }, [p](int v) { p->leanCents = v; },
                      "Each spoke tilts inside its slot by how far its note is from the tempered pitch: clockwise "
                      "when sharp, anticlockwise when flat. Magnified makes a few cents visible."));
    f.push_back(popup("Note names",
                      {{"Sharps (C♯, F♯)", static_cast<int>(kathos::pitch::Accidentals::Sharps)},
                       {"Flats (D♭, G♭)", static_cast<int>(kathos::pitch::Accidentals::Flats)}},
                      [p] { return p->accidentals; }, [p](int v) { p->accidentals = v; }));
    {
        std::vector<std::pair<std::string, int>> ranges;
        for (int db : kRangeChoices) ranges.emplace_back(std::to_string(db) + " dB", db);
        f.push_back(popup("Range", ranges, [p] { return p->rangeDb; }, [p](int v) { p->rangeDb = v; },
                          "How far below the loudest note a note still shows: the spokes run from this many dB "
                          "below it at the middle to the loudest at the rim."));
    }

    f.push_back(section("Analysis"));
    f.push_back(checkbox("Fold harmonics into their note", [p] { return p->foldHarmonics; },
                         [p](bool v) { p->foldHarmonics = v; },
                         "A note's overtones sound other notes: a C's third harmonic is a G, its fifth an E. Folded, "
                         "they count towards the note that made them, so the wheel shows the notes played. Off, "
                         "every partial shows where it is heard."));
    f.push_back(popup("Focus",
                      {{"Off: every peak", static_cast<int>(Focus::Off)},
                       {"Normal", static_cast<int>(Focus::Normal)},
                       {"Strong: busy mixes", static_cast<int>(Focus::Strong)}},
                      [p] { return p->focus; }, [p](int v) { p->focus = v; },
                      "Keeps whole tracks readable. A peak counts only when it looks like a held note: as sharp "
                      "as a steady tone makes it, standing clear of the spectrum round it, at one pitch for a "
                      "moment (60 ms, Strong 100 ms). Drum hits, noise and the pitch sweep of a kick or an 808 "
                      "then light no notes, while sung vibrato still counts. Quiet parts still show: this is about "
                      "what a sound is, not how loud."));
    f.push_back(popup("Resolution",
                      {{"Fast (low notes blur)", static_cast<int>(Resolution::Fast)},
                       {"Fine", static_cast<int>(Resolution::Fine)},
                       {"Finest (bass, slower)", static_cast<int>(Resolution::Finest)}},
                      [p] { return p->resolution; }, [p](int v) { p->resolution = v; },
                      "How much audio each look takes: 0.17, 0.34 or 0.68 s at 48 kHz, and about as much at "
                      "other rates. More tells low notes a semitone apart, less follows quick changes."));
    {
        Row r = slider("Release", kMinReleaseMs, kMaxReleaseMs, [p] { return p->releaseMs; },
                       [p](double v) { p->releaseMs = static_cast<int>(v); },
                       [](double v) { return fmt("%.0f ms", v); },
                       "How slowly a note's spoke falls once it stops. Spokes rise at once.");
        r.step = 10;
        f.push_back(r);
    }
    {
        Row r = slider("Reference (A4)", kMinReferenceTenths / 10.0, kMaxReferenceTenths / 10.0,
                       [p] { return p->referenceTenths / 10.0; },
                       [p](double v) { p->referenceTenths = static_cast<int>(std::lround(v * 10.0)); },
                       [](double v) { return fmt("%.1f Hz", v); },
                       std::string("The frequency of A4 the lean is measured against.") +
                           (_plugin.hasPanels() ? " In Kathos Suite the Tuner and the Compass share one reference: changing it here changes both." : ""));
        r.step = 0.1;
        f.push_back(r);
    }
    f.push_back(slider("Threshold", kMinGateDb, kMaxGateDb, [p] { return p->gateDb; },
                       [p](double v) { p->gateDb = static_cast<int>(v); }, [](double v) { return fmt("%.0f dBFS", v); },
                       "Quieter partials are ignored: set it just above the noise floor. For a busy wheel use "
                       "Focus or Range rather than a high threshold, which hides quiet passages too."));

    // In Kathos Suite these would be on the General tab, once for every panel.
    if (!_plugin.hasPanels()) kathos::editor::addInputSection(f, _plugin);

    f.push_back(section("Appearance"));
    f.back().lastColumn = true;
    f.push_back(kathos::editor::appearanceRow(s.appearance));
    f.push_back(kathos::editor::textSizeRow(s.textSize, kTextSizes,
                                            "The note names round the wheel, and the loudest note and its cents in the "
                                            "middle. A chord name fills the middle at any size."));
    f.push_back(kathos::editor::themeRow(
        s, kathos::editor::themeChoices(compassThemes(), kathos::meter::kMeterThemeMenuOrder),
        "A color preset for the spokes, the loudest note, text and background"));
    for (int i = 0; i < kColorCount; ++i) f.push_back(colorPair(kColorNames[i], s.light[i], s.dark[i]));
    return f;
}

} // namespace

std::unique_ptr<kathos::Editor> makeCompassEditor(CompassModule& module, uint32_t width, uint32_t height) {
    return std::make_unique<CompassEditor>(module, width, height);
}
