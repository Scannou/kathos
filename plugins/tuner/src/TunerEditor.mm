//
//  TunerEditor.mm
//  kathos-tuner
//
//  Owns the tuner view and the pitch engine. On every display frame it
//  feeds the engine the audio received since the previous frame and has
//  the view draw the result. Also describes the settings page, the factory
//  presets and the tuner's own right-click items.
//

#include "TunerEditor.h"

#import <kathos/render/EditorRootView.h>
#import <kathos/render/Menus.h>
#import <kathos/render/TunerView.h>

#include <kathos/meter/MeterThemes.h>
#include <kathos/plugin/EditorSupport.h>
#include <kathos/tuner/TunerEngine.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {

using namespace kathos::tuner;
using kathos::ui::Form;

// Most frames taken in one display frame (0.17 s at 192 kHz); after a longer
// stall the engine resumes at "now".
constexpr size_t kMaxFramesPerTick = 32768;
// A host hands audio over a buffer at a time, so a frame often finds nothing
// new. Only a gap longer than this is a stop: from then on time passes
// without audio and the history scrolls on.
constexpr double kStallSeconds = 0.3;

std::string fmt(const char* format, double v) {
    char s[48];
    std::snprintf(s, sizeof(s), format, v);
    return s;
}

std::vector<std::pair<std::string, TunerSettings>> factoryPresets() {
    std::vector<std::pair<std::string, TunerSettings>> out;
    out.emplace_back("Default", TunerSettings{});

    TunerSettings guitar;
    guitar.lowestHz = 60;
    out.emplace_back("Guitar", guitar);

    TunerSettings bass;
    bass.lowestHz = 25;
    out.emplace_back("Bass (5 and 6 strings)", bass);

    TunerSettings strings;
    strings.lowestHz = 120;
    strings.response = static_cast<int>(Response::Smooth);
    out.emplace_back("Violin, viola, voice", strings);

    TunerSettings needle;
    needle.view = static_cast<int>(View::Needle);
    out.emplace_back("Needle only", needle);

    TunerSettings practice;
    practice.view = static_cast<int>(View::History);
    practice.historySeconds = 20;
    practice.toleranceCents = 5;
    out.emplace_back("Intonation practice", practice);

    TunerSettings orchestra;
    orchestra.referenceTenths = 4420;
    out.emplace_back("Orchestra (A4 = 442 Hz)", orchestra);

    TunerSettings baroque;
    baroque.referenceTenths = 4150;
    out.emplace_back("Baroque (A4 = 415 Hz)", baroque);
    return out;
}

class TunerEditor final : public kathos::Editor {
public:
    TunerEditor(TunerModule& module, uint32_t width, uint32_t height)
        : _module(module), _plugin(module.plugin()), _reader(module.ring()), _settings(module.settings()) {
        _params.changed(_plugin);
        _lr.resize(kMaxFramesPerTick * 2);

        const NSRect frame = NSMakeRect(0, 0, width, height);
        _view = [[KathosTunerView alloc] initWithFrame:frame];
        _view.engine = &_engine;
        _root = [[KathosEditorRootView alloc] initWithFrame:frame content:_view title:@"Tuner"];
        [_root setVersion:@KATHOS_VERSION
              description:@"Chromatic tuner with a pitch history and settled-pitch readout"
                      url:@KATHOS_PROJECT_URL];

        TunerEditor* editor = this;
        _root.makeForm = ^Form { return editor->buildForm(); };
        _root.settingsPanel.onChange = ^{ editor->edited(); };
        _root.presetMenu = ^NSMenu* { return editor->presetMenu(); };
        _root.isFrozen = ^BOOL { return editor->_plugin.frozen(); };
        _root.toggleFreeze = ^{ kathos::editor::toggleFreeze(editor->_plugin); };
        _root.requestResize = ^BOOL(NSSize size) {
            return editor->_plugin.requestEditorResize(static_cast<uint32_t>(std::max(0.0, size.width)),
                                                       static_cast<uint32_t>(std::max(0.0, size.height)));
        };
        _root.extendMenu = ^(NSMenu* menu) { editor->addMenuItems(menu); };
        _view.onFrame = ^(double timestamp) { editor->tick(timestamp); };
        _view.onToggleScale = ^{ editor->toggleScale(); };

        apply();
    }

    ~TunerEditor() override {
        [_view stopAnimating];
        _view.engine = nullptr;
        [_root removeFromSuperview];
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
    void showAbout() override { [_root showAbout]; }

    void* settingsWindow() override { return (__bridge void*)_root.settingsWindow; }

    void setVisible(bool visible) override {
        _root.hidden = !visible;
        if (visible) _reader.skipToNow();
    }

    void settingsChanged() override {
        _settings = _module.settings();
        apply();
        [_root reloadSettings];
    }

private:
    // Push _settings to the view and the engine.
    void apply() {
        // The brand takes the theme's main color, as the logo README asks.
        [_root setBrandLightColor:_settings.light[ColorInTune] darkColor:_settings.dark[ColorInTune]];
        [_root setAppearanceMode:_settings.appearance];
        [_view applySettings:_settings];
        if (_engine.sampleRate() > 0) _engine.update(engineSettings(_settings));
        [_view refresh];
    }

    // A control on the settings page changed _settings.
    void edited() {
        _module.setSettings(_settings);
        _settings = _module.settings();
        apply();
    }

    void applyPreset(const TunerSettings& preset) {
        TunerSettings s = preset;
        s.appearance = _settings.appearance;
        _module.setSettings(s);
        settingsChanged();
    }

    NSMenu* presetMenu() {
        TunerEditor* editor = this;
        return kathos::ui::makePresetMenu(
            kathos::editor::presetSource<TunerSettings>(_module, factoryPresets(),
                                                       [editor](const TunerSettings& s) { editor->applyPreset(s); }),
            _root.dialogAnchor);
    }

    void toggleScale() {
        _settings.needleScale = _settings.needleScale == static_cast<int>(NeedleScale::Fine)
                                    ? static_cast<int>(NeedleScale::Linear)
                                    : static_cast<int>(NeedleScale::Fine);
        edited();
        [_root reloadSettings];
    }

    void clearHistory() {
        _engine.reset();
        [_view refresh];
    }

    void setView(View view) {
        _settings.view = static_cast<int>(view);
        edited();
        [_root reloadSettings];
    }

    // The tuner's part of the right-click menu.
    void addMenuItems(NSMenu* menu) {
        TunerEditor* editor = this;
        [menu addItem:[NSMenuItem separatorItem]];
        [menu addItem:[KathosMenuItem itemWithTitle:@"Clear History" handler:^{ editor->clearHistory(); }]];
        [menu addItem:[NSMenuItem separatorItem]];
        const auto view = [&](NSString* title, View value) {
            // A block captures C++ references as references: copy the
            // pointer so the handler does not read this function's stack.
            TunerEditor* const target = editor;
            KathosMenuItem* item = [KathosMenuItem itemWithTitle:title handler:^{ target->setView(value); }];
            item.state = _settings.view == static_cast<int>(value) ? NSControlStateValueOn : NSControlStateValueOff;
            [menu addItem:item];
        };
        view(@"Needle and History", View::NeedleAndHistory);
        view(@"Needle", View::Needle);
        view(@"History", View::History);
    }

    Form buildForm();

    void tick(double now) {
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
        const double elapsed = _lastTick > 0 ? std::clamp(now - _lastTick, 0.0, 1.0) : 0.0;
        _lastTick = now;

        const double sampleRate = _module.sampleRate();
        if (sampleRate > 0 && sampleRate != _engine.sampleRate()) {
            _engine.configure(engineSettings(_settings), sampleRate);
            _reader.skipToNow();
        }

        size_t frames = 0;
        if (sampleRate > 0) {
            frames = _reader.readNew(_lr.data(), kMaxFramesPerTick).frames;
            const float gain = _plugin.analysisGain();
            if (gain != 1.0f) {
                for (size_t i = 0; i < frames * 2; ++i) _lr[i] *= gain;
            }
        }
        if (frames > 0) {
            _engine.process(_lr.data(), frames, 2);
            _sinceAudio = 0.0;
        } else {
            _sinceAudio += elapsed;
            if (_sinceAudio > kStallSeconds) _engine.idle(elapsed);
        }

        // Nothing on screen moves once the last note has scrolled out.
        const double shown = _settings.view == static_cast<int>(View::Needle) ? 0.0 : [_view historySpanSeconds];
        const auto& segments = _engine.segments();
        const bool moving = !segments.empty() && segments.back().end >= _engine.time() - shown - 0.5;
        if (!moving && _restShown) return;
        _restShown = !moving;
        [_view refresh];
    }

    TunerModule& _module;
    kathos::PluginBase& _plugin;   // parameters and source
    kathos::AudioRingReader _reader;
    TunerSettings _settings;   // what the settings page edits
    TunerEngine _engine;
    kathos::editor::ParamWatch _params;
    std::vector<float> _lr;   // interleaved L/R read this frame
    double _lastTick = 0.0;
    double _sinceAudio = 0.0;
    bool _wasFrozen = false;
    bool _restShown = false;
    KathosTunerView* _view = nil;
    KathosEditorRootView* _root = nil;
};

Form TunerEditor::buildForm() {
    using namespace kathos::ui;
    TunerSettings& s = _settings;
    TunerSettings* p = &s;
    Form f;

    f.push_back(section("Tuning"));
    {
        Row r = slider("Reference (A4)", kMinReferenceTenths / 10.0, kMaxReferenceTenths / 10.0,
                       [p] { return p->referenceTenths / 10.0; },
                       [p](double v) { p->referenceTenths = static_cast<int>(std::lround(v * 10.0)); },
                       [](double v) { return fmt("%.1f Hz", v); },
                       std::string("The frequency of A4; every other note follows from it. 440 Hz is the standard; "
                                   "orchestras often tune to 442 or 443 Hz, baroque ensembles to 415 Hz.") +
                           (_plugin.hasPanels() ? " In Kathos Suite the Tuner and the Compass share one reference: changing it here changes both." : ""));
        r.step = 0.1;
        f.push_back(r);
    }
    f.push_back(popup("Lowest note",
                      {{"A0 and below: 5-string bass, piano", 25},
                       {"E1 (41 Hz): bass", 40},
                       {"C2 (65 Hz): guitar, cello, voice", 60},
                       {"C3 (131 Hz): violin, viola, high voices", 120}},
                      [p] { return p->lowestHz; }, [p](int v) { p->lowestHz = v; },
                      "The lowest note looked for. A higher one answers faster: the tuner listens to a little "
                      "over two periods of it (about 85 ms for A0 and below, 55 ms for E1, 37 ms for C2)."));
    {
        Row r = slider("In tune within", kMinToleranceCents, kMaxToleranceCents, [p] { return p->toleranceCents; },
                       [p](double v) { p->toleranceCents = static_cast<int>(v); },
                       [](double v) { return fmt("±%.0f cents", v); },
                       "The needle, the note and the history turn the in-tune color within this many cents.");
        f.push_back(r);
    }
    f.push_back(popup("Note names",
                      {{"Sharps (C♯, F♯)", static_cast<int>(kathos::pitch::Accidentals::Sharps)},
                       {"Flats (D♭, G♭)", static_cast<int>(kathos::pitch::Accidentals::Flats)}},
                      [p] { return p->accidentals; }, [p](int v) { p->accidentals = v; }));
    {
        Row r = slider("Threshold", kMinGateDb, kMaxGateDb, [p] { return p->gateDb; },
                       [p](double v) { p->gateDb = static_cast<int>(v); }, [](double v) { return fmt("%.0f dBFS", v); },
                       "Quieter input is ignored, so the needle rests between notes and background noise does not "
                       "move it.");
        f.push_back(r);
    }

    // Two cards, so the page balances over its columns: the needle (and the
    // view), and the history (hidden with it).
    const auto noHistory = [p] { return p->view == static_cast<int>(View::Needle); };
    const auto noNeedle = [p] { return p->view == static_cast<int>(View::History); };
    f.push_back(section("Display"));
    f.push_back(popup("View",
                      {{"Needle and history", static_cast<int>(View::NeedleAndHistory)},
                       {"Needle", static_cast<int>(View::Needle)},
                       {"History", static_cast<int>(View::History)}},
                      [p] { return p->view; }, [p](int v) { p->view = v; },
                      "Too small an editor for both (under 220 points tall with the history above or below, "
                      "under 380 wide with it beside) shows the needle alone."));
    {
        Row r = popup("Main number",
                      {{"Live: where the pitch is now", static_cast<int>(MainReadout::Live)},
                       {"Settled: where the note ends up", static_cast<int>(MainReadout::Settled)}},
                      [p] { return p->mainReadout; }, [p](int v) { p->mainReadout = v; },
                      "Which value shows large, the other beside it. Settled is the note after its attack: the "
                      "value to tune to.");
        r.visible = [noNeedle] { return !noNeedle(); };
        f.push_back(r);
    }
    {
        Row r = popup("Scale",
                      {{"Fine: room near 0", static_cast<int>(NeedleScale::Fine)}, {"Linear", static_cast<int>(NeedleScale::Linear)}},
                      [p] { return p->needleScale; }, [p](int v) { p->needleScale = v; },
                      "Fine stretches the middle of the arc: \u00B110 cents take about 40 % of each half. The "
                      "FINE / LINEAR tag on the needle toggles it.");
        r.visible = [noNeedle] { return !noNeedle(); };
        f.push_back(r);
    }
    f.push_back(popup("Needle response",
                      {{"Fast", static_cast<int>(Response::Fast)},
                       {"Normal", static_cast<int>(Response::Normal)},
                       {"Smooth", static_cast<int>(Response::Smooth)}},
                      [p] { return p->response; }, [p](int v) { p->response = v; },
                      "How quickly the needle and the cents follow the pitch."));
    f.push_back(checkbox("Settled pitch", [p] { return p->showSettled; }, [p](bool v) { p->showSettled = v; },
                         "Where each note settles once its attack is over (a plucked string starts sharp): a mark "
                         "on the arc, a readout, and a dashed line in the history."));
    f.push_back(checkbox("Frequency", [p] { return p->showHz; }, [p](bool v) { p->showHz = v; },
                         "The frequency in Hz under the cents, beside A4's."));

    const auto inHistory = [&onlyIf = noHistory](Row r) {
        r.visible = [onlyIf] { return !onlyIf(); };
        return r;
    };
    f.push_back(inHistory(section("History")));
    {
        Row r = popup("Position",
                      {{"Below the needle", static_cast<int>(HistorySide::Below)},
                       {"Above the needle", static_cast<int>(HistorySide::Above)},
                       {"Left of the needle", static_cast<int>(HistorySide::Left)},
                       {"Right of the needle", static_cast<int>(HistorySide::Right)}},
                      [p] { return p->historySide; }, [p](int v) { p->historySide = v; },
                      "Beside the needle suits a wide, short editor, such as a strip above the DAW.");
        r.visible = [p] { return p->view == static_cast<int>(View::NeedleAndHistory); };
        f.push_back(r);
    }
    {
        std::vector<std::pair<std::string, int>> spans;
        for (int sec : kHistoryChoices) spans.emplace_back(std::to_string(sec) + " seconds", sec);
        f.push_back(inHistory(popup("Length", spans, [p] { return p->historySeconds; },
                                    [p](int v) { p->historySeconds = v; },
                                    "In Kathos Suite, right above or below a Spectrogram scrolling sideways, the "
                                    "history takes its width and speed instead.")));
    }
    f.push_back(inHistory(popup("Range",
                                {{"Auto: \u00B150, \u00B175 when needed", static_cast<int>(HistoryScale::Auto)},
                                 {"\u00B150 cents", static_cast<int>(HistoryScale::Fixed50)},
                                 {"\u00B175 cents", static_cast<int>(HistoryScale::Fixed75)}},
                                [p] { return p->historyScale; }, [p](int v) { p->historyScale = v; },
                                "Auto widens to \u00B175 while a note settles more than 50 cents off, and narrows "
                                "again 2 s after.")));
    f.push_back(inHistory(popup("Detail",
                                {{"Clean: held notes", static_cast<int>(HistoryDetail::Clean)},
                                 {"More: short notes too", static_cast<int>(HistoryDetail::More)},
                                 {"Everything found", static_cast<int>(HistoryDetail::Everything)}},
                                [p] { return p->historyDetail; }, [p](int v) { p->historyDetail = v; },
                                "Clean suits nearly everything. More and Everything are a last resort for dense "
                                "mixes: they show a little more of what is found, and more of it is wrong, as the "
                                "tuner follows one note at a time.")));

    // In Kathos Suite these would be on the General tab, once for every panel.
    if (!_plugin.hasPanels()) kathos::editor::addInputSection(f, _plugin);

    f.push_back(section("Appearance"));
    f.back().lastColumn = true;
    f.push_back(kathos::editor::appearanceRow(s.appearance));
    {
        static constexpr const char* kSizeNames[] = {"Small", "Medium", "Large", "Extra large"};
        std::vector<std::pair<std::string, int>> sizes;
        for (size_t i = 0; i < std::size(kTextSizes); ++i) {
            sizes.emplace_back(std::string(kSizeNames[i]) + " (" + std::to_string(kTextSizes[i]) + " pt)", kTextSizes[i]);
        }
        f.push_back(popup("Text size", sizes, [p] { return p->textSize; }, [p](int v) { p->textSize = v; },
                          "The readouts under the note, the arc's scale, and the history's labels and scale. The note itself grows with the editor."));
    }
    f.push_back(popup("Theme", kathos::editor::themeChoices(tunerThemes(), kathos::meter::kMeterThemeMenuOrder),
                      [p] { return p->theme; },
                      [p](int v) {
                          if (v == 0) p->theme = 0;
                          else applyTheme(*p, v);
                      },
                      "A color preset for the needle, the history, text and background"));
    for (int i = 0; i < kColorCount; ++i) f.push_back(colorPair(kColorNames[i], s.light[i], s.dark[i]));
    return f;
}

} // namespace

std::unique_ptr<kathos::Editor> makeTunerEditor(TunerModule& module, uint32_t width, uint32_t height) {
    return std::make_unique<TunerEditor>(module, width, height);
}
