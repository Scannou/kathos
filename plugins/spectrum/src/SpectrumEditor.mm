//
//  SpectrumEditor.mm
//  kathos-spectrum (ported from foo_jl_spectrum_mac SpectrumController.mm / SpectrumPreferences.mm)
//
//  Owns the spectrum view and, on every display frame, pulls the audio played
//  since the previous frame from the plugin's ring buffer, runs it through the
//  analyzer and hands the bar levels to the view. Also describes the settings
//  page and the factory presets.
//

#include "SpectrumEditor.h"

#import <kathos/render/EditorRootView.h>
#import <kathos/render/Menus.h>
#import <kathos/render/SpectrumView.h>

#include <kathos/core/AudioRing.h>
#include <kathos/core/AutoTop.h>
#include <kathos/plugin/EditorSupport.h>
#include <kathos/spectrum/SpectrumAnalyzer.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {

using namespace kathos::spectrum;
using kathos::ui::Form;

// Longest stretch read in one frame. After a stall (window hidden, UI
// blocked) the analyzer resumes near "now" instead of replaying the gap. Longer
// than any host buffer (8192 frames at 44.1 kHz are 0.19 s): audio comes a
// buffer at a time, and what is over the limit is never analysed.
constexpr double kMaxWindowSeconds = 0.2;
// Covers kMaxWindowSeconds up to 192 kHz, and all the ring holds.
constexpr size_t kMaxFramesPerTick = kSpectrumRingFrames;
// Longest time one frame moves auto gain on by. While the window is covered no
// frames are drawn: that time is not quiet music, and the scale should glide.
constexpr double kMaxAutoTopStep = 0.1;
constexpr CGFloat kToolbarGap = 8.0;   // between the toolbar and the labels right of the plot

std::string fmt(const char* format, double v) {
    char s[48];
    std::snprintf(s, sizeof(s), format, v);
    return s;
}

std::vector<std::pair<std::string, SpectrumSettings>> factoryPresets() {
    std::vector<std::pair<std::string, SpectrumSettings>> out;
    out.emplace_back("Default", SpectrumSettings{});

    SpectrumSettings bars;
    bars.drawMode = DrawModeBars;
    bars.barCount = 48;
    bars.barsSmoothingMode = SmoothingAttackDecay;
    bars.smoothing = 60;
    bars.freqScale = FreqScaleLog;
    out.emplace_back("Classic bars", bars);

    SpectrumSettings rta;
    rta.curveStyle = CurveStyleFilled;
    rta.curveOctaveFraction = 3;
    rta.freqScale = FreqScaleLog;
    rta.fftSize = 8192;
    rta.rmsMs = 500;
    out.emplace_back("RTA, 1/3 octave", rta);

    SpectrumSettings detail;
    detail.curveStyle = CurveStyleLine;
    detail.curveOctaveFraction = 0;
    detail.fftSize = 16384;
    detail.window = WindowBlackmanHarris;
    detail.freqScale = FreqScaleLog;
    detail.rangeDb = 120;
    out.emplace_back("Fine detail", detail);

    SpectrumSettings ms;
    ms.stereoMode = StereoMidSide;
    ms.curveStyle = CurveStyleLine;
    ms.curveOctaveFraction = 12;
    out.emplace_back("Mid + side", ms);

    // Like a hardware 1/3-octave analyzer: release 20 dB/s, peaks held 2 s
    // then falling 15 dB/s.
    SpectrumSettings hw;
    hw.drawMode = DrawModeBars;
    hw.barCount = kBarCountThirdOctave;
    hw.ledSegments = true;
    hw.ledGlowMs = 500;
    hw.barsSmoothingMode = SmoothingPeak;
    hw.releaseDbPerSec = 20;
    hw.peakHold = true;
    hw.peakHoldMs = 2000;
    hw.peakFallDbPerSec = 15;
    hw.stereoMode = StereoLouder;
    hw.autoGain = false;
    hw.topDb = 0;
    hw.rangeDb = 50;
    hw.slopeTenths = 0;
    out.emplace_back("Hardware RTA", hw);
    return out;
}

class SpectrumEditor final : public kathos::Editor {
public:
    SpectrumEditor(SpectrumModule& module, uint32_t width, uint32_t height)
        : _module(module), _plugin(module.plugin()), _reader(module.ring()), _settings(module.settings()) {
        _lr.resize(kMaxFramesPerTick * 2);
        _params.changed(_plugin);

        const NSRect frame = NSMakeRect(0, 0, width, height);
        _view = [[KathosSpectrumView alloc] initWithFrame:frame];
        _root = [[KathosEditorRootView alloc] initWithFrame:frame content:_view title:@"Analyzer"];
        [_root setVersion:@KATHOS_VERSION description:@"Real-time spectrum analyzer" url:@KATHOS_PROJECT_URL];

        SpectrumEditor* editor = this;
        _root.makeForm = ^Form { return editor->buildForm(); };
        _root.settingsPanel.onChange = ^{ editor->edited(); };
        _root.presetMenu = ^NSMenu* { return editor->presetMenu(); };
        _root.isFrozen = ^BOOL { return editor->_plugin.frozen(); };
        _root.toggleFreeze = ^{ kathos::editor::toggleFreeze(editor->_plugin); };
        _root.requestResize = ^BOOL(NSSize size) {
            return editor->_plugin.requestEditorResize(static_cast<uint32_t>(std::max(0.0, size.width)),
                                                       static_cast<uint32_t>(std::max(0.0, size.height)));
        };
        _view.onFrame = ^(double timestamp) { editor->tick(timestamp); };
        _view.onClick = ^{ editor->resetPeaks(); };
        _root.extendMenu = ^(NSMenu* menu) {
            [menu addItem:[NSMenuItem separatorItem]];
            [menu addItem:[KathosMenuItem itemWithTitle:@"Reset Peaks" handler:^{ editor->resetPeaks(); }]];
        };

        apply();
        pushToView();
    }

    ~SpectrumEditor() override {
        [_view stopAnimating];
        [_root detach];
        _root = nil;
        _view = nil;
    }

    bool attach(void* parent) override {
        NSView* parentView = (__bridge NSView*)parent;
        if (parentView == nil) return false;
        [parentView addSubview:_root];
        _reader.skipToNow();
        return true;
    }

    void setSize(uint32_t width, uint32_t height) override {
        [_root setFrameSize:NSMakeSize(width, height)];
    }

    void* view() const override { return (__bridge void*)_root; }

    void resetPeaks() {
        _analyzer.resetPeaks();
        pushToView();
    }
    void showAbout() override { [_root showAbout]; }

    void* settingsWindow() override { return (__bridge void*)_root.settingsWindow; }

    void setVisible(bool visible) override {
        _root.hidden = !visible;
        if (visible) {
            // Start clean rather than from levels frozen when it was hidden.
            _reader.skipToNow();
            _analyzer.reset();
            pushToView();
        }
    }

    void settingsChanged() override {
        _settings = _module.settings();
        apply();
        [_root reloadSettings];
    }

private:
    // Push _settings to the view and the analyzer.
    void apply() {
        // The brand takes the theme's main color, as the logo README asks.
        [_root setBrandLightColor:_settings.light.bar darkColor:_settings.dark.bar];
        [_root setAppearanceMode:_settings.appearance];
        [_view applySettings:_settings];
        // Auto gain starts from the Top setting when it is switched on.
        if (_settings.autoGain) {
            _autoTop.configure(kathos::AutoTop::Settings::forDisplay(static_cast<float>(_settings.rangeDb)));
            if (!_autoTopOn) _autoTop.reset(static_cast<float>(_settings.topDb));
            _shownTop = _autoTop.topDb();
            [_view setTopDb:_shownTop];
        }
        _autoTopOn = _settings.autoGain;
        _analyzer.configure(currentAnalyzerSettings(static_cast<int>([_view autoBarCount])));
        pushToView();
    }

    // The analyzer's settings, with the top auto gain has moved to.
    SpectrumAnalyzer::Settings currentAnalyzerSettings(int barCount) const {
        SpectrumAnalyzer::Settings a = analyzerSettings(_settings, barCount);
        if (_autoTopOn) a.topDb = _autoTop.topDb();
        return a;
    }

    // A control on the settings page changed _settings.
    void edited() {
        _module.setSettings(_settings);
        _settings = _module.settings();
        apply();
    }

    void applyPreset(const SpectrumSettings& preset) {
        SpectrumSettings s = preset;
        s.appearance = _settings.appearance;
        _module.setSettings(s);
        settingsChanged();
    }

    NSMenu* presetMenu() {
        SpectrumEditor* editor = this;
        return kathos::ui::makePresetMenu(
            kathos::editor::presetSource<SpectrumSettings>(_module, factoryPresets(),
                                                         [editor](const SpectrumSettings& s) { editor->applyPreset(s); }),
            _root.dialogAnchor);
    }

    Form buildForm();

    // In Curve mode and with "Auto" bars the bar count follows the view.
    void syncBarCount() {
        if (!_settings.viewSizedBars()) return;
        const int count = static_cast<int>([_view autoBarCount]);
        if (count != _analyzer.settings().barCount) _analyzer.configure(currentAnalyzerSettings(count));
    }

    // The toolbar stays over the plot, left of the labels beside it.
    void placeToolbar() {
        const CGFloat inset = [_view plotInsetRight] + kToolbarGap;
        if (std::fabs(_root.toolbarInsetRight - inset) > 0.5) _root.toolbarInsetRight = inset;
    }

    void tick(double now) {
        placeToolbar();
        if (_params.changed(_plugin)) {
            [_root reloadSettings];
            _plugin.reloadAppSettings();
        }
        [_root refreshFreeze];
        [_root snapContentToPixels];
        // Frozen: the picture holds; on release it continues from "now".
        if (_plugin.frozen()) {
            _wasFrozen = true;
            return;
        }
        if (_wasFrozen) {
            _wasFrozen = false;
            _reader.skipToNow();
            _lastTick = now;
        }

        // Real elapsed time drives smoothing and falls, so a late frame does
        // not slow them down.
        const double dt = _lastTick > 0 ? now - _lastTick : 1.0 / 60.0;
        _lastTick = now;

        const double sampleRate = _module.sampleRate();
        if (sampleRate > 0) {
            _analyzer.setSampleRate(sampleRate);
            [_view setSampleRate:sampleRate];
            const auto maxFrames = std::min(kMaxFramesPerTick,
                                            static_cast<size_t>(std::ceil(sampleRate * kMaxWindowSeconds)));
            const size_t frames = _reader.readNew(_lr.data(), maxFrames).frames;
            const float gain = _plugin.analysisGain();
            if (gain != 1.0f) {
                for (size_t i = 0; i < frames * 2; ++i) _lr[i] *= gain;
            }
            _analyzer.process(_lr.data(), frames);
            // Before the tick reads the spectrum, so a louder one already fits.
            // Without new audio too, so a glide to the next step finishes.
            if (_autoTopOn) {
                const float top = _autoTop.process(_analyzer.loudestDb(), std::min(dt, kMaxAutoTopStep));
                if (top != _shownTop) {
                    _shownTop = top;
                    _analyzer.setTopDb(top);
                    [_view setTopDb:top];
                }
            }
        }
        syncBarCount();

        const bool live = _analyzer.tick(dt);
        // Redraw while there is audio or levels are still settling.
        if (live || _analyzer.isActive() || _wasActive || [_view isGlowing]) pushToView();
        _wasActive = _analyzer.isActive();
    }

    void pushToView() {
        const auto& bars = _analyzer.bars();
        const auto& side = _analyzer.side();
        [_view setBars:bars.data()
                shadow:_analyzer.shadow().data()
                 peaks:_analyzer.peaks().data()
                  side:(side.size() == bars.size() ? side.data() : nullptr)
                 count:static_cast<NSInteger>(bars.size())];
    }

    SpectrumModule& _module;
    kathos::PluginBase& _plugin;   // parameters and source
    kathos::AudioRingReader _reader;
    SpectrumSettings _settings;   // what the settings page edits
    SpectrumAnalyzer _analyzer;
    kathos::editor::ParamWatch _params;
    kathos::AutoTop _autoTop;        // the top while auto gain is on
    bool _autoTopOn = false;
    float _shownTop = 0.0f;       // the top the analyzer and view have
    std::vector<float> _lr;       // interleaved L/R read this frame
    double _lastTick = 0.0;
    bool _wasActive = false;
    bool _wasFrozen = false;
    KathosSpectrumView* _view = nil;
    KathosEditorRootView* _root = nil;
};

Form SpectrumEditor::buildForm() {
    using namespace kathos::ui;
    SpectrumSettings& s = _settings;
    SpectrumSettings* p = &s;
    const auto curve = [p] { return p->drawMode == DrawModeCurve; };
    const auto bars = [p] { return p->drawMode == DrawModeBars; };
    Form f;

    f.push_back(section("Display"));
    f.push_back(popup("Draw mode", {{"Curve", DrawModeCurve}, {"Bars", DrawModeBars}},
                      [p] { return p->drawMode; }, [p](int v) { p->drawMode = v; },
                      "Curve follows the spectrum smoothly; Bars group it into bands, like a graphic EQ."));
    {
        Row r = popup("Curve style",
                      {{"Filled", CurveStyleFilled}, {"Line", CurveStyleLine}, {"Color bars", CurveStyleColorBars},
                       {"Line + color bars", CurveStyleLineColorBars}},
                      [p] { return p->curveStyle; }, [p](int v) { p->curveStyle = v; },
                      "Color bars are stripes that get brighter where a frequency is louder");
        r.visible = curve;
        f.push_back(r);
    }
    {
        Row r = popup("Curve detail",
                      {{"Full", 0}, {"1/24 octave", 24}, {"1/12 octave", 12}, {"1/6 octave", 6}, {"1/3 octave", 3}},
                      [p] { return p->curveOctaveFraction; }, [p](int v) { p->curveOctaveFraction = v; },
                      "Full draws every FFT bin; an octave fraction averages the power around each point for a "
                      "smoother curve");
        r.visible = curve;
        f.push_back(r);
    }
    {
        Row r = slider("Color bar brightness", 10, 100, [p] { return p->colorBarBrightness; },
                       [p](double v) { p->colorBarBrightness = static_cast<int>(v); },
                       [](double v) { return fmt("%.0f %%", v); }, "How strong the loudest color bar gets");
        r.visible = curve;
        r.enabled = [p] { return p->curveStyle == CurveStyleColorBars || p->curveStyle == CurveStyleLineColorBars; };
        f.push_back(r);
    }
    {
        std::vector<std::pair<std::string, int>> counts{{"Auto", kBarCountAuto},
                                                        {"1/3 octave (ISO)", kBarCountThirdOctave}};
        for (int n : {16, 24, 32, 48, 64, 96, 128, 192, 256, 384, 512}) counts.emplace_back(std::to_string(n), n);
        Row r = popup("Bars", counts, [p] { return p->barCount; }, [p](int v) { p->barCount = v; },
                      "Auto draws one bar per 2 points of width. 1/3 octave: the standard bands, 20, 25, "
                      "31.5 Hz ... 16, 20 kHz, each showing its loudest part");
        r.visible = bars;
        f.push_back(r);
    }
    {
        Row r = popup("Bar style", {{"Solid", BarStyleSolid}, {"Gradient", BarStyleGradient}, {"Spectrum", BarStyleSpectrum}},
                      [p] { return p->barStyle; }, [p](int v) { p->barStyle = v; },
                      "Gradient darkens towards the bottom; Spectrum colors each bar by its frequency.");
        r.visible = bars;
        f.push_back(r);
    }
    {
        Row r = slider("Bar gap", 0, 80, [p] { return p->gapPercent; },
                       [p](double v) { p->gapPercent = static_cast<int>(v); },
                       [](double v) { return fmt("%.0f %%", v); });
        r.visible = bars;
        f.push_back(r);
    }
    {
        Row r = checkbox("LED segments", [p] { return p->ledSegments; }, [p](bool v) { p->ledSegments = v; },
                         "Bars split into segments like a hardware analyzer; unlit segments glow faintly");
        r.visible = bars;
        f.push_back(r);
    }
    {
        Row r = popup("Afterglow", {{"Off", 0}, {"0.25 s", 250}, {"0.5 s", 500}, {"1 s", 1000}},
                      [p] { return p->ledGlowMs; }, [p](int v) { p->ledGlowMs = v; },
                      "A segment the level has left glows dimly and fades out over this time, like a phosphor. "
                      "Shorter follows the music more closely");
        r.visible = [p] { return p->drawMode == DrawModeBars && p->ledSegments; };
        f.push_back(r);
    }
    f.push_back(popup("Orientation", {{"Horizontal", OrientationHorizontal}, {"Vertical", OrientationVertical}},
                      [p] { return p->orientation; }, [p](int v) { p->orientation = v; }));
    f.push_back(section("Levels"));
    f.push_back(checkbox("Auto gain", [p] { return p->autoGain; }, [p](bool v) { p->autoGain = v; },
                         "Levels shown stay exact: only the visible window moves, and the dB scale with it. Its top "
                         "follows the loudest level in 5 dB steps, so quiet and loud material both fill the "
                         "display: up at once when a peak nears the top, down only after 5 seconds of quieter "
                         "material."));
    {
        Row r = checkbox("Show AUTO tag", [p] { return p->showAutoTag; }, [p](bool v) { p->showAutoTag = v; },
                         "A small AUTO in the corner of the plot while auto gain moves the scale");
        r.enabled = [p] { return p->autoGain; };
        f.push_back(r);
    }
    {
        Row r = slider("Top", kMinTopDb, kMaxTopDb, [p] { return p->topDb; },
                       [p](double v) { p->topDb = static_cast<int>(v); }, [](double v) { return fmt("%.0f dB", v); },
                       "Level at the top of the display; lower it to fill the height with quiet material");
        r.enabled = [p] { return !p->autoGain; };
        f.push_back(r);
    }
    {
        std::vector<std::pair<std::string, int>> ranges;
        for (int r : kRangeDbChoices) ranges.emplace_back(std::to_string(r) + " dB", r);
        f.push_back(popup("Range", ranges, [p] { return p->rangeDb; }, [p](int v) { p->rangeDb = v; },
                          "dB from the top of the display to the bottom"));
    }
    f.push_back(section("Show"));
    // Color bars alone draw no line: no peak line and no legend either.
    const auto peaksDrawn = [p] { return !p->colorBarsOnly(); };
    {
        Row r = checkbox("Show peaks", [p] { return p->peakHold; }, [p](bool v) { p->peakHold = v; },
                         "Peak caps in Bars mode, a peak line in Curve mode; not drawn with color bars alone");
        r.enabled = peaksDrawn;
        f.push_back(r);
    }
    {
        Row r = checkbox("Shadow fill", [p] { return p->shadowFill; }, [p](bool v) { p->shadowFill = v; },
                         "Dim, slow-falling fill behind the levels (LED bars have Afterglow instead)");
        r.enabled = [p] { return !(p->drawMode == DrawModeBars && p->ledSegments); };
        f.push_back(r);
    }
    f.push_back(checkbox("Show dB scale", [p] { return p->showDbGuides; }, [p](bool v) { p->showDbGuides = v; }));
    {
        Row r = checkbox("dB unit on the scale", [p] { return p->showDbUnit; }, [p](bool v) { p->showDbUnit = v; },
                         "\"dB\" after the top value; off, the scale column is narrower");
        r.enabled = [p] { return p->showDbGuides; };
        f.push_back(r);
    }
    f.push_back(checkbox("Show frequency axis", [p] { return p->showFreqAxis; }, [p](bool v) { p->showFreqAxis = v; },
                         "Frequency gridlines and labels (in Bars mode, each bar's centre frequency)"));
    {
        Row r = checkbox("Show legend", [p] { return p->showLegend; }, [p](bool v) { p->showLegend = v; },
                         "The Live / Peak hold key in the plot's top-left corner");
        r.visible = curve;
        r.enabled = peaksDrawn;
        f.push_back(r);
    }

    f.push_back(section("Analysis"));
    {
        std::vector<std::pair<std::string, int>> sizes;
        for (int n : kFftSizes) sizes.emplace_back(std::to_string(n), n);
        f.push_back(popup("FFT size", sizes, [p] { return p->fftSize; }, [p](int v) { p->fftSize = v; },
                          "Larger sizes resolve low frequencies better but react more slowly"));
    }
    f.push_back(popup("Window", {{"Hann", WindowHann}, {"Blackman-Harris", WindowBlackmanHarris}},
                      [p] { return p->window; }, [p](int v) { p->window = v; },
                      "Blackman-Harris keeps loud tones from spilling into quiet neighbours, at the cost of wider "
                      "peaks"));
    f.push_back(popup("Channels",
                      {{"Mono (L + R)", StereoMono},
                       {"Mid + side", StereoMidSide},
                       {"Left", StereoLeft},
                       {"Right", StereoRight},
                       {"Louder of L / R", StereoLouder}},
                      [p] { return p->stereoMode; }, [p](int v) { p->stereoMode = v; },
                      "Mid + side adds the stereo difference (L-R) as a second line. Louder of L / R shows, at "
                      "each frequency, the louder channel: a sound panned hard to one side reads its full "
                      "level, where Mono shows it 6 dB lower"));
    {
        Row r = popup("Frequency scale",
                      {{"Logarithmic", FreqScaleLog},
                       {"Linear", FreqScaleLinear},
                       {"Logarithmic (compact bass)", FreqScaleSoftLog}},
                      [p] { return p->freqScale; }, [p](int v) { p->freqScale = v; },
                      "Logarithmic gives every octave the same width. Compact bass keeps the highs logarithmic "
                      "but gives the lowest octaves less room. 1/3-octave bars are always logarithmic.");
        r.enabled = [p] { return !p->thirdOctaveBars(); };
        f.push_back(std::move(r));
    }
    f.push_back(number("Lowest frequency (Hz)", 10, 1000, [p] { return p->minHz; }, [p](int v) { p->minHz = v; }));
    f.push_back(number("Highest frequency (Hz)", 1000, 96000, [p] { return p->maxHz; }, [p](int v) { p->maxHz = v; },
                       "Limited to half the sample rate"));
    f.push_back(slider("Slope", 0, kMaxSlopeTenths, [p] { return p->slopeTenths; },
                       [p](double v) { p->slopeTenths = static_cast<int>(v); },
                       [](double v) { return fmt("%.1f dB/oct", v / 10.0); },
                       "Tilts the drawing around 1 kHz so high frequencies sit higher, as music's spectrum falls "
                       "with frequency. A viewing aid: the hover readout shows the true level, without it."));

    f.push_back(section("Motion"));
    f.push_back(popup("Smoothing mode",
                      {{"Attack / decay", SmoothingAttackDecay}, {"RMS average", SmoothingRms}, {"Peak", SmoothingPeak}},
                      [p] { return p->activeSmoothingMode(); }, [p](int v) { p->setActiveSmoothingMode(v); },
                      "RMS average averages signal power over time, so levels rise and fall evenly like a "
                      "real-time analyzer. Peak rises at once and falls at a steady rate, like a hardware "
                      "analyzer"));
    {
        Row r = slider("Release", kMinReleaseDbPerSec, kMaxReleaseDbPerSec, [p] { return p->releaseDbPerSec; },
                       [p](double v) { p->releaseDbPerSec = static_cast<int>(v); },
                       [](double v) { return fmt("%.0f dB/s", v); },
                       "How fast the bars fall; 20 dB/s is a common hardware setting");
        r.visible = [p] { return p->activeSmoothingMode() == SmoothingPeak; };
        f.push_back(r);
    }
    {
        Row r = slider("Smoothing", 0, 100, [p] { return p->smoothing; },
                       [p](double v) { p->smoothing = static_cast<int>(v); }, [](double v) { return fmt("%.0f", v); },
                       "Higher values make levels rise and fall more slowly.");
        r.visible = [p] { return p->activeSmoothingMode() == SmoothingAttackDecay; };
        f.push_back(r);
    }
    {
        Row r = slider("Averaging time", 0, kMaxRmsMs, [p] { return p->rmsMs; },
                       [p](double v) { p->rmsMs = static_cast<int>(v); }, [](double v) { return fmt("%.0f ms", v); },
                       "Time the power is averaged over: longer is steadier, shorter follows transients.");
        r.step = 10;
        r.visible = [p] { return p->activeSmoothingMode() == SmoothingRms; };
        f.push_back(r);
    }
    {
        Row r = slider("Shadow fall", 0, 100, [p] { return p->shadowFallSpeed; },
                       [p](double v) { p->shadowFallSpeed = static_cast<int>(v); },
                       [](double v) { return fmt("%.0f", v); }, "How fast the shadow falls (higher = faster)");
        r.enabled = [p] { return p->shadowFill && !(p->drawMode == DrawModeBars && p->ledSegments); };
        f.push_back(r);
    }
    {
        Row r = slider("Peak fall", kMinPeakFallDbPerSec, kMaxPeakFallDbPerSec, [p] { return p->peakFallDbPerSec; },
                       [p](double v) { p->peakFallDbPerSec = static_cast<int>(v); },
                       [](double v) { return fmt("%.0f dB/s", v); }, "How fast peaks fall after their hold");
        r.enabled = [p] { return p->peakHold && !p->colorBarsOnly(); };
        f.push_back(r);
    }
    {
        Row r = slider("Peak hold", 0, kMaxPeakHoldMs, [p] { return p->peakHoldMs; },
                       [p](double v) { p->peakHoldMs = static_cast<int>(v); },
                       [](double v) { return fmt("%.0f ms", v); }, "How long a peak stays before it falls");
        r.step = 10;
        r.enabled = [p] { return p->peakHold && !p->colorBarsOnly() && !p->peakHoldForever; };
        f.push_back(r);
    }
    {
        Row r = checkbox("Hold peaks until clicked", [p] { return p->peakHoldForever; },
                         [p](bool v) { p->peakHoldForever = v; },
                         "The peaks stay at the highest level so far, e.g. over a whole song, until you click "
                         "the plot or choose Reset Peaks");
        r.enabled = [p] { return p->peakHold && !p->colorBarsOnly(); };
        f.push_back(r);
    }

    // In Kathos Suite these are on the General tab, once for every panel.
    if (!_plugin.hasPanels()) kathos::editor::addInputSection(f, _plugin);

    f.push_back(section("Appearance"));
    f.back().lastColumn = true;
    f.push_back(kathos::editor::appearanceRow(s.appearance));
    f.push_back(popup("Theme", kathos::editor::themeChoices(kThemes, kThemeMenuOrder), [p] { return p->theme; },
                      [p](int v) {
                          if (v == 0) p->theme = 0;
                          else applyTheme(*p, v);
                      },
                      "A color preset for levels, background and grid"));
    f.push_back(slider("Grid opacity", 0, 100, [p] { return p->gridOpacity; },
                       [p](double v) { p->gridOpacity = static_cast<int>(v); },
                       [](double v) { return fmt("%.0f %%", v); }));
    {
        static constexpr const char* kSizeNames[] = {"Small", "Medium", "Large", "Extra large"};
        std::vector<std::pair<std::string, int>> sizes;
        for (size_t i = 0; i < std::size(kTextSizes); ++i) {
            sizes.emplace_back(std::string(kSizeNames[i]) + " (" + std::to_string(kTextSizes[i]) + " pt)", kTextSizes[i]);
        }
        f.push_back(popup("Text size", sizes, [p] { return p->textSize; }, [p](int v) { p->textSize = v; },
                          "Frequency and dB labels, the legend and the hover readout"));
    }
    const auto custom = [p] { p->theme = 0; };
    f.push_back(colorPair("Levels", s.light.bar, s.dark.bar, custom));
    f.push_back(colorPair("Background", s.light.background, s.dark.background, custom));
    f.push_back(colorPair("Grid", s.light.grid, s.dark.grid, custom));
    return f;
}

} // namespace

std::unique_ptr<kathos::Editor> makeSpectrumEditor(SpectrumModule& module, uint32_t width, uint32_t height) {
    return std::make_unique<SpectrumEditor>(module, width, height);
}
