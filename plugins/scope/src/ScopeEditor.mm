//
//  ScopeEditor.mm
//  kathos-scope (ported from foo_jl_vectorscope_mac VectorscopeController.mm / VectorscopePreferences.mm)
//
//  Owns the scope view and, on every display frame, pulls the audio played
//  since the previous frame from the plugin's ring buffer, analyses it and
//  hands points and correlation readings to the view. Also describes the
//  settings page and the factory presets.
//

#include "ScopeEditor.h"

#import <kathos/render/AppKitView.h>
#import <kathos/render/ScopeView.h>

#include <kathos/plugin/AnalyzerEditor.h>
#include <kathos/scope/StereoAnalysis.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

using namespace kathos::scope;
using kathos::stereo::StereoAnalyzer;
using kathos::editor::fmt;
using kathos::ui::Form;

// Longest stretch analysed in one frame. After a stall (window hidden, UI
// blocked) the scope resumes at "now" instead of replaying the gap. Longer
// than any host buffer (8192 frames at 44.1 kHz are 0.19 s): audio comes a
// buffer at a time, and what is over the limit is never shown.
constexpr double kMaxWindowSeconds = 0.2;
// Covers kMaxWindowSeconds up to 192 kHz, and all the ring holds.
constexpr size_t kMaxFramesPerTick = kScopeRingFrames;
// Blocks quieter than this (-80 dBFS) leave the trace alone. A stopped DAW
// keeps sending digital silence, which would otherwise burn a dot into the
// centre instead of letting the afterglow fade as it does in foobar2000.
constexpr float kTraceGate = 1e-4f;

std::vector<std::pair<std::string, ScopeSettings>> factoryPresets() {
    std::vector<std::pair<std::string, ScopeSettings>> out;
    out.emplace_back("Default", ScopeSettings{});

    ScopeSettings lissajous;
    lissajous.style = ScopeStyleLissajous;
    out.emplace_back("Lissajous", lissajous);

    // The default splits trace and meter into bands; this is the plain look.
    ScopeSettings single;
    single.traceColorMode = TraceColorSingle;
    single.correlationMode = CorrelationSingle;
    out.emplace_back("Single colour", single);

    ScopeSettings dots;
    dots.drawMode = DrawModeDots;
    dots.persistenceMs = 150;
    out.emplace_back("Dots", dots);

    ScopeSettings amber;
    applyTheme(amber, 12);   // P3 amber
    amber.persistenceMs = 800;
    amber.brightness = 45;
    out.emplace_back("Long afterglow (amber)", amber);
    return out;
}

class ScopeEditor final
    : public kathos::editor::StreamEditor<ScopeSettings, kathos::ui::AppKitView<KathosScopeView>> {
public:
    ScopeEditor(ScopeModule& module, uint32_t width, uint32_t height)
        : StreamEditor(module, width, height, "Vectorscope", "Vectorscope with tri-band phase correlation",
                       kMaxFramesPerTick),
          _xy(kMaxFramesPerTick * 2) {
        apply();
    }
    ~ScopeEditor() override { close(); }

private:
    Presets factoryPresets() const override { return ::factoryPresets(); }

    void apply() override {
        const ScopeSettings& s = _settings;
        applyLook(s.light.trace, s.dark.trace);
        [_view.get() applySettings:s];

        StereoAnalyzer::Settings a;
        a.integrationSeconds = s.integrationMs / 1000.0;
        // The band meters only run while their bars are on screen.
        a.multiband = s.showCorrelation && s.correlationMode == CorrelationBands;
        a.lissajous = s.style == ScopeStyleLissajous;
        a.bandTrace = s.traceColorMode == TraceColorBands;
        a.lowHz = s.lowHz;
        a.highHz = s.highHz;
        a.autoGain = s.autoGain;
        a.manualGain = static_cast<float>(std::pow(10.0, s.gainDb / 20.0));
        _analyzer.configure(a);
    }

    Form buildForm() override;

    void advance(double elapsed) override {
        // Real elapsed time drives the afterglow and meter decay, so a late
        // frame does not slow the fade. Capped so the first frame after the
        // view was hidden does not wipe everything at once.
        const double dt = std::clamp(elapsed, 0.0, 0.1);
        const double sampleRate = _module.sampleRate();
        size_t frames = 0;
        if (sampleRate > 0) frames = readAudio(static_cast<size_t>(std::ceil(sampleRate * kMaxWindowSeconds)));
        if (frames > 0) {
            _analyzer.process(_lr.data(), frames, sampleRate, _xy.data());
            if (kathos::stereo::blockPeak(_lr.data(), frames) < kTraceGate) frames = 0;
        } else {
            _analyzer.idle(dt);
        }

        float bands[StereoAnalyzer::BandCount];
        BOOL bandsSilent[StereoAnalyzer::BandCount];
        const float* bandXY[StereoAnalyzer::BandCount];
        for (int b = 0; b < StereoAnalyzer::BandCount; ++b) {
            bands[b] = _analyzer.bandCorrelation(b);
            bandsSilent[b] = _analyzer.bandSilent(b);
            bandXY[b] = frames > 0 ? _analyzer.bandPoints(b) : nullptr;
        }
        [_view.get() setCorrelation:_analyzer.correlation()
                       silent:_analyzer.silent()
                        bands:bands
                  bandsSilent:bandsSilent];
        [_view.get() advanceTrace:(frames > 0 ? _xy.data() : nullptr)
                      bands:bandXY
                      count:static_cast<NSInteger>(frames)
                 sampleRate:sampleRate
                  deltaTime:dt];
    }

    StereoAnalyzer _analyzer;
    std::vector<float> _xy;   // the goniometer points of the audio read
};

Form ScopeEditor::buildForm() {
    using namespace kathos::ui;
    ScopeSettings& s = _settings;
    ScopeSettings* p = &s;
    Form f;

    f.push_back(section("Vectorscope"));
    f.push_back(popup("Style",
                      {{"Goniometer (Mid / Side)", ScopeStyleGoniometer}, {"Lissajous (Left / Right)", ScopeStyleLissajous}},
                      [p] { return p->style; }, [p](int v) { p->style = v; },
                      "Goniometer draws mono upright; Lissajous plots left against right, so mono is a diagonal"));
    f.push_back(popup("Trace", {{"Lines", DrawModeLines}, {"Dots", DrawModeDots}}, [p] { return p->drawMode; },
                      [p](int v) { p->drawMode = v; },
                      "Lines join the samples and draw fast movement dimmer, like an oscilloscope tube"));
    {
        Row r = slider("Dot size", 0, kMaxDotSize, [p] { return p->dotSizeTenths; },
                       [p](double v) { p->dotSizeTenths = v < kMinDotSize ? 0 : static_cast<int>(v); },
                       [](double v) { return v < kMinDotSize ? std::string("Auto") : fmt("%.1f pt", v / 10.0); },
                       "Size of each dot; Auto grows gently with the scope");
        r.step = 5;
        r.visible = [p] { return p->drawMode == DrawModeDots; };
        f.push_back(r);
    }
    f.push_back(popup("Trace color", {{"Single", TraceColorSingle}, {"Low / Mid / High", TraceColorBands}},
                      [p] { return p->traceColorMode; }, [p](int v) { p->traceColorMode = v; },
                      "Color the trace by frequency band, split at the crossovers below"));
    {
        Row r = slider("Afterglow", kMinPersistenceMs, kMaxPersistenceMs, [p] { return p->persistenceMs; },
                       [p](double v) { p->persistenceMs = static_cast<int>(v); },
                       [](double v) { return fmt("%.0f ms", v); }, "How long the trace takes to fade");
        r.step = 10;
        f.push_back(r);
    }
    f.push_back(slider("Brightness", 0, 100, [p] { return p->brightness; },
                       [p](double v) { p->brightness = static_cast<int>(v); },
                       [](double v) { return fmt("%.0f %%", v); }));
    f.push_back(checkbox("Auto gain", [p] { return p->autoGain; }, [p](bool v) { p->autoGain = v; },
                         "Scale the picture so quiet and loud material both fill the scope"));
    {
        Row r = slider("Fixed gain", 0, kMaxGainDb, [p] { return p->gainDb; },
                       [p](double v) { p->gainDb = static_cast<int>(v); },
                       [](double v) { return fmt("%.0f dB", v); },
                       "Picture gain with auto gain off (0 dB: full scale touches the outline)");
        r.enabled = [p] { return !p->autoGain; };
        f.push_back(r);
    }

    f.push_back(section("Correlation meter"));
    f.push_back(checkbox("Show correlation meter", [p] { return p->showCorrelation; },
                         [p](bool v) { p->showCorrelation = v; },
                         "+1 = mono, 0 = wide or unrelated, below 0 = out of phase"));
    const auto meter = [p] { return p->showCorrelation; };
    const auto add = [&f, &meter](Row r) {
        r.enabled = meter;
        f.push_back(std::move(r));
    };
    add(popup("Bands", {{"Single", CorrelationSingle}, {"Low / Mid / High", CorrelationBands}},
              [p] { return p->correlationMode; }, [p](int v) { p->correlationMode = v; },
              "Three bands show which part of the spectrum is out of phase"));
    add(popup("Position",
              {{"Auto", kathos::scope_layout::MeterAuto},
               {"Bottom", kathos::scope_layout::MeterBottom},
               {"Top", kathos::scope_layout::MeterTop},
               {"Left", kathos::scope_layout::MeterLeft},
               {"Right", kathos::scope_layout::MeterRight}},
              [p] { return p->meterPosition; }, [p](int v) { p->meterPosition = v; },
              "Auto puts the meter below or to the right, whichever leaves the larger scope"));
    add(slider("Bar thickness", kMinBarThickness, kMaxBarThickness, [p] { return p->barThickness; },
               [p](double v) { p->barThickness = static_cast<int>(v); }, [](double v) { return fmt("%.0f pt", v); }));
    {
        Row r = slider("Response time", kMinIntegrationMs, kMaxIntegrationMs, [p] { return p->integrationMs; },
                       [p](double v) { p->integrationMs = static_cast<int>(v); },
                       [](double v) { return fmt("%.0f ms", v); }, "Time window the reading is averaged over");
        r.step = 10;
        add(r);
    }
    {
        Row r = slider("Range hold", 0, kMaxRangeHoldMs, [p] { return p->rangeHoldMs; },
                       [p](double v) { p->rangeHoldMs = static_cast<int>(v); },
                       [](double v) { return v <= 0 ? std::string("Off") : fmt("%.0f ms", v); },
                       "A dim band shows how far the reading has swung recently; each end is held this long");
        r.step = 50;
        add(r);
    }
    add(number("Low / mid crossover (Hz)", kMinLowHz, kMaxLowHz, [p] { return p->lowHz; },
               [p](int v) { p->lowHz = v; }, "Split for the band meters and the band-colored trace"));
    add(number("Mid / high crossover (Hz)", kMinHighHz, kMaxHighHz, [p] { return p->highHz; },
               [p](int v) { p->highHz = v; }, "Split for the band meters and the band-colored trace"));

    // In Kathos Suite these are on the General tab, once for every panel.
    if (!_plugin.hasPanels()) kathos::editor::addInputSection(f, _plugin);

    f.push_back(section("Appearance"));
    f.back().lastColumn = true;
    f.push_back(kathos::editor::appearanceRow(s.appearance));
    f.push_back(kathos::editor::themeRow(s, kathos::editor::themeChoices(kThemes, kThemeMenuOrder),
                                         "A color preset for trace, background, grid and bands"));
    f.push_back(checkbox("Show grid", [p] { return p->showGrid; }, [p](bool v) { p->showGrid = v; },
                         "Full-scale outline, level guides and the mid / side and left / right axes"));
    f.push_back(checkbox("Show labels", [p] { return p->showLabels; }, [p](bool v) { p->showLabels = v; },
                         "L / R / M / S around the scope and the correlation meter's scale"));
    f.push_back(slider("Grid opacity", 0, 100, [p] { return p->gridOpacity; },
                       [p](double v) { p->gridOpacity = static_cast<int>(v); },
                       [](double v) { return fmt("%.0f %%", v); }));
    {
        Row r = kathos::editor::textSizeRow(s.textSize, kTextSizes,
                                            "The labels, the correlation readouts and their scale");
        r.enabled = [p] { return p->showLabels; };
        f.push_back(std::move(r));
    }
    const auto custom = [p] { p->theme = 0; };
    f.push_back(colorPair("Trace", s.light.trace, s.dark.trace, custom));
    f.push_back(colorPair("Background", s.light.background, s.dark.background, custom));
    f.push_back(colorPair("Grid", s.light.grid, s.dark.grid, custom));
    f.push_back(colorPair("Low band", s.light.bands[0], s.dark.bands[0], custom));
    f.push_back(colorPair("Mid band", s.light.bands[1], s.dark.bands[1], custom));
    f.push_back(colorPair("High band", s.light.bands[2], s.dark.bands[2], custom));
    return f;
}

} // namespace

std::unique_ptr<kathos::Editor> makeScopeEditor(ScopeModule& module, uint32_t width, uint32_t height) {
    return std::make_unique<ScopeEditor>(module, width, height);
}
