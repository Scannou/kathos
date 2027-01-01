//
//  MeterEditor.cpp
//  kathos-meter (ported from foo_jl_levelmeter_mac LevelMeterController.mm / LevelMeterPreferences.mm)
//
//  Owns the meter view and, on every display frame, has the measurement take
//  in the audio received since the previous frame and hands its readings to
//  the view. Also describes the settings page, the factory presets and the
//  meter's own right-click items.
//

#include "MeterEditor.h"

#include <kathos/plugin/AnalyzerEditor.h>
#include <kathos/render/MeterView.h>

#include <vector>

namespace {

using namespace kathos::meter;
using kathos::editor::fmt;
using kathos::ui::Form;

std::vector<std::pair<std::string, MeterSettings>> factoryPresets() {
    std::vector<std::pair<std::string, MeterSettings>> out;
    out.emplace_back("Default", MeterSettings{});

    MeterSettings levels;
    levels.showLoudness = false;
    levels.showCorrelation = false;
    levels.showBalance = false;
    out.emplace_back("Levels only", levels);

    MeterSettings analog;
    analog.style = static_cast<int>(MeterStyle::Analog);
    out.emplace_back("Analog VU", analog);

    // Loud modern masters pin a -18 dBFS reference at the top of the scale.
    MeterSettings loud = analog;
    loud.face = static_cast<int>(FaceStyle::Dark);
    loud.referenceDb = -10;
    out.emplace_back("Analog VU, loud masters", loud);

    MeterSettings k14;
    k14.scale = static_cast<int>(ScaleType::K14);
    out.emplace_back("K-14", k14);

    MeterSettings broadcast;
    broadcast.targetLufs = -23;
    out.emplace_back("Broadcast (EBU R128)", broadcast);
    return out;
}

class MeterEditor final : public kathos::editor::AnalyzerEditor<MeterSettings, MeterView> {
public:
    MeterEditor(MeterModule& module, MeterMeasurement& measurement, uint32_t width, uint32_t height)
        : AnalyzerEditor(module, width, height, "Meter", "Peak, RMS and loudness meter with an analog VU look"),
          _measurement(measurement) {
        _view.onResetPeaks = [this] { resetPeaks(); };
        _view.onResetLoudness = [this] { resetLoudness(); };
        _view.onFiguresSize = [this](int size) {
            draggedSize() = size;
            edited();
        };
        apply();
    }
    ~MeterEditor() override { close(); }

private:
    // The figures' size as dragged, in the direction the meter is drawn.
    int& draggedSize() { return _view.vertical() ? _settings.figuresHeight : _settings.figuresWidth; }

    Presets factoryPresets() const override { return ::factoryPresets(); }

    void apply() override {
        applyLook(_settings.light[ColorLevel], _settings.dark[ColorLevel]);
        _view.applySettings(_settings);
        _measurement.settingsChanged();
        show();
    }

    // The readings as they are now, whether or not anything moves.
    void show() { _view.showSnapshot(_measurement.snapshot()); }
    void resume() override { show(); }

    void resetPeaks() {
        _measurement.resetPeaks();
        show();
    }

    void resetLoudness() {
        _measurement.resetLoudness();
        show();
    }

    kathos::ui::Menu menuItems() override {
        const bool dragged = draggedSize() != 0;
        return {
            kathos::ui::menuLine(),
            {"Reset Peaks", [this] { resetPeaks(); }},
            {"Reset Loudness", [this] { resetLoudness(); }},
            {"Reset Divider",
             [this] {
                 draggedSize() = 0;
                 editedInView();
             },
             false, dragged},
            kathos::ui::menuLine(),
            choice("Digital", &MeterSettings::style, static_cast<int>(MeterStyle::Digital)),
            choice("Analog VU", &MeterSettings::style, static_cast<int>(MeterStyle::Analog)),
        };
    }

    Form buildForm() override;

    void tick(double) override {
        // The measurement goes on while the picture is frozen.
        _measurement.update();
        if (_plugin.frozen()) return;
        // Once everything has fallen back there is nothing left to animate.
        const bool settled = _measurement.settled();
        if (settled && _settledShown) return;
        _settledShown = settled;
        show();
    }

    MeterMeasurement& _measurement;
    bool _settledShown = false;
};

Form MeterEditor::buildForm() {
    using namespace kathos::ui;
    MeterSettings& s = _settings;
    MeterSettings* p = &s;
    const auto digital = [p] { return p->style == static_cast<int>(MeterStyle::Digital); };
    const auto analog = [p] { return p->style == static_cast<int>(MeterStyle::Analog); };
    const auto dbfsScale = [p] {
        return p->style == static_cast<int>(MeterStyle::Digital) && p->scale == static_cast<int>(ScaleType::Dbfs);
    };
    // Rows that do not apply to the chosen style are not shown.
    const auto onlyIf = [](Row r, std::function<bool()> visible) {
        r.visible = std::move(visible);
        return r;
    };
    Form f;

    f.push_back(section("Display"));
    f.push_back(popup("Style",
                      {{"Digital", static_cast<int>(MeterStyle::Digital)}, {"Analog VU", static_cast<int>(MeterStyle::Analog)}},
                      [p] { return p->style; }, [p](int v) { p->style = v; },
                      "Bars with loudness and stereo figures, or moving-coil needle faces."));
    f.push_back(onlyIf(popup("Orientation",
                             {{"Auto", static_cast<int>(Orientation::Auto)},
                              {"Vertical", static_cast<int>(Orientation::Vertical)},
                              {"Horizontal", static_cast<int>(Orientation::Horizontal)}},
                             [p] { return p->orientation; }, [p](int v) { p->orientation = v; },
                             "Auto runs the bars along the editor's longer side."),
                       digital));
    f.push_back(onlyIf(popup("Bars",
                             {{"Peak + RMS", static_cast<int>(BarMode::PeakAndRms)},
                              {"Peak", static_cast<int>(BarMode::Peak)},
                              {"RMS", static_cast<int>(BarMode::Rms)}},
                             [p] { return p->barMode; }, [p](int v) { p->barMode = v; },
                             "Peak + RMS: the wide bar is RMS, the slim column above it the peak."),
                       digital));
    f.push_back(onlyIf(popup("Scale",
                             {{"dBFS", static_cast<int>(ScaleType::Dbfs)},
                              {"K-20", static_cast<int>(ScaleType::K20)},
                              {"K-14", static_cast<int>(ScaleType::K14)},
                              {"K-12", static_cast<int>(ScaleType::K12)}},
                             [p] { return p->scale; }, [p](int v) { p->scale = v; },
                             "K-system: 0 at -20 / -14 / -12 dBFS; green below 0, yellow to +4, red above."),
                       digital));
    f.push_back(onlyIf(popup("Scale spacing",
                             {{"Extended top", static_cast<int>(ScaleSpacing::Extended)},
                              {"Linear", static_cast<int>(ScaleSpacing::Linear)}},
                             [p] { return p->spacing; }, [p](int v) { p->spacing = v; },
                             "Extended gives the top 20 dB half the bar."),
                       digital));
    {
        std::vector<std::pair<std::string, int>> floors;
        for (int db : kFloorChoices) floors.emplace_back(std::to_string(db) + " dB", db);
        f.push_back(onlyIf(popup("Range", floors, [p] { return p->floorDb; }, [p](int v) { p->floorDb = v; },
                                 "Level at the bottom of the bars."),
                           digital));
    }
    f.push_back(onlyIf(checkbox("LED segments", [p] { return p->segments; }, [p](bool v) { p->segments = v; },
                                "Bars split into segments like an LED meter."),
                       digital));

    f.push_back(onlyIf(section("Show"), digital));
    f.push_back(onlyIf(checkbox("Readouts", [p] { return p->showReadouts; }, [p](bool v) { p->showReadouts = v; },
                                "Held peak of each channel and the current loudness values."),
                       digital));
    f.push_back(onlyIf(checkbox("Loudness", [p] { return p->showLoudness; }, [p](bool v) { p->showLoudness = v; },
                                "Momentary and short-term bars; integrated, range, true peak and PLR."),
                       digital));
    {
        const auto figures = [&](Row r) {
            r.visible = digital;
            r.enabled = [p] { return p->showLoudness; };
            return r;
        };
        f.push_back(figures(popup("Loudness figures", {{"Large integrated loudness", 0}, {"Small, for a larger graph", 1}},
                                  [p] { return p->compactFigures ? 1 : 0; }, [p](int v) { p->compactFigures = v == 1; },
                                  "Where the large number has no room, the figures are small either way.")));
        f.push_back(figures(checkbox("Loudness graph", [p] { return p->showHistory; }, [p](bool v) { p->showHistory = v; },
                                     "Short-term loudness of the last 60 seconds against the target, beside the large "
                                     "number or under the figures, where there is room.")));
        f.push_back(figures(checkbox("Measurement time", [p] { return p->showElapsed; }, [p](bool v) { p->showElapsed = v; },
                                     "Beside the large number: how long the integrated loudness has been measuring "
                                     "(mm:ss), and a button to start it again. A click on the loudness figures does "
                                     "that too.")));
    }
    f.push_back(onlyIf(checkbox("Correlation", [p] { return p->showCorrelation; },
                                [p](bool v) { p->showCorrelation = v; }, "+1 mono, 0 wide, below 0 out of phase."),
                       digital));
    f.push_back(onlyIf(checkbox("Balance", [p] { return p->showBalance; }, [p](bool v) { p->showBalance = v; },
                                "Which channel is louder; full scale at 12 dB."),
                       digital));

    f.push_back(section("Levels"));
    f.push_back(checkbox("True peak (4x oversampled)", [p] { return p->truePeak; }, [p](bool v) { p->truePeak = v; },
                         "Catches peaks between samples, which can pass 0 dBFS after conversion."));
    {
        Row r = slider("RMS window", kMinRmsMs, kMaxRmsMs, [p] { return p->rmsMs; },
                       [p](double v) { p->rmsMs = static_cast<int>(v); }, [](double v) { return fmt("%.0f ms", v); },
                       "Time the RMS level is averaged over.");
        r.step = 10;
        r.visible = digital;
        r.enabled = [p] { return p->barMode != static_cast<int>(BarMode::Peak); };
        f.push_back(r);
    }
    {
        Row r = checkbox("RMS +3 dB", [p] { return p->rmsSinePeak; }, [p](bool v) { p->rmsSinePeak = v; },
                         "A full-scale sine reads 0 dB on both peak and RMS (AES17).");
        r.visible = digital;
        r.enabled = [p] { return p->barMode != static_cast<int>(BarMode::Peak); };
        f.push_back(r);
    }
    f.push_back(onlyIf(slider("Peak fall", kMinPeakFallTenths, kMaxPeakFallTenths, [p] { return p->peakFallTenths; },
                              [p](double v) { p->peakFallTenths = static_cast<int>(v); },
                              [](double v) { return fmt("%.1f dB/s", v / 10.0); },
                              "11.8 dB/s is the usual digital meter rate (20 dB in 1.7 s)."),
                       digital));
    {
        Row r = slider("Peak hold", 0, kMaxPeakHoldMs, [p] { return p->peakHoldMs; },
                       [p](double v) { p->peakHoldMs = static_cast<int>(v); },
                       [](double v) { return v < 50 ? std::string("Off") : fmt("%.1f s", v / 1000.0); },
                       "How long the hold line stays before it falls.");
        r.step = 100;
        r.visible = digital;
        r.enabled = [p] { return !p->holdForever; };
        f.push_back(r);
    }
    f.push_back(onlyIf(checkbox("Hold peaks until clicked", [p] { return p->holdForever; },
                                [p](bool v) { p->holdForever = v; },
                                "The hold line stays at the highest peak until you click the bars."),
                       digital));
    {
        std::vector<std::pair<std::string, int>> runs;
        for (int n : kOverSampleChoices) {
            runs.emplace_back(n == 1 ? std::string("1 sample (any peak)")
                                     : std::to_string(n) + " samples" + (n == 3 ? " (mastering)" : ""),
                              n);
        }
        f.push_back(onlyIf(popup("Clip light after", runs, [p] { return p->overSamples; },
                                 [p](int v) { p->overSamples = v; },
                                 "The light above each bar comes on when this many samples in a row reach full "
                                 "scale (0 dBFS), and stays on until clicked. 3 is the usual test for a real "
                                 "clip; with 1 any peak at 0 dBFS lights it (a true peak with True peak on)."),
                           digital));
    }
    f.push_back(onlyIf(slider("Warning from", kMinZoneDb, 0, [p] { return p->warnDb; },
                              [p](double v) { p->warnDb = static_cast<int>(v); },
                              [](double v) { return fmt("%.0f dBFS", v); }),
                       dbfsScale));
    f.push_back(onlyIf(slider("Over from", kMinZoneDb, 0, [p] { return p->overDb; },
                              [p](double v) { p->overDb = static_cast<int>(v); },
                              [](double v) { return fmt("%.0f dBFS", v); },
                              "Where the bars turn the warning and over colors (dBFS scale)."),
                       dbfsScale));

    f.push_back(onlyIf(section("Loudness"), digital));
    f.push_back(onlyIf(popup("Target",
                             {{"-9 LUFS (club, loud masters)", -9},
                              {"-11 LUFS", -11},
                              {"-14 LUFS (streaming)", -14},
                              {"-16 LUFS (podcasts, Apple)", -16},
                              {"-18 LUFS", -18},
                              {"-23 LUFS (EBU R128)", -23},
                              {"-24 LUFS (ATSC A/85)", -24}},
                             [p] { return p->targetLufs; }, [p](int v) { p->targetLufs = v; },
                             "Marker on the loudness bars; readings above it turn the warning color."),
                       digital));

    f.push_back(onlyIf(section("Analog"), analog));
    f.push_back(onlyIf(popup("Face",
                             {{"Vintage", static_cast<int>(FaceStyle::Vintage)},
                              {"Dark", static_cast<int>(FaceStyle::Dark)},
                              {"Theme colors", static_cast<int>(FaceStyle::Theme)}},
                             [p] { return p->face; }, [p](int v) { p->face = v; },
                             "The Vintage and Dark faces keep their own colors."),
                       analog));
    f.push_back(onlyIf(popup("Meters",
                             {{"Auto", static_cast<int>(NeedleLayout::Auto)},
                              {"Two faces", static_cast<int>(NeedleLayout::Pair)},
                              {"One face, two needles", static_cast<int>(NeedleLayout::Single)}},
                             [p] { return p->needleLayout; }, [p](int v) { p->needleLayout = v; },
                             "Auto puts two faces side by side or stacked, whichever is bigger."),
                       analog));
    f.push_back(onlyIf(popup("Ballistics",
                             {{"VU (300 ms)", static_cast<int>(NeedleBallistics::VU)},
                              {"PPM, DIN style", static_cast<int>(NeedleBallistics::PpmDin)},
                              {"PPM, BBC / EBU style", static_cast<int>(NeedleBallistics::PpmBbc)},
                              {"PPM, Nordic style", static_cast<int>(NeedleBallistics::PpmNordic)}},
                             [p] { return p->needle; }, [p](int v) { p->needle = v; },
                             "VU averages over 300 ms; PPMs rise fast and fall slowly."),
                       analog));
    f.push_back(onlyIf(slider("Reference", kMinReferenceDb, kMaxReferenceDb, [p] { return p->referenceDb; },
                              [p](double v) { p->referenceDb = static_cast<int>(v); },
                              [](double v) { return fmt("0 VU = %.0f dBFS", v); },
                              "The sine level that reads 0 VU. Around -10 dBFS suits loud modern masters."),
                       analog));
    f.push_back(onlyIf(checkbox("Peak LED", [p] { return p->peakLed; }, [p](bool v) { p->peakLed = v; },
                                "A lamp on each face that lights when a peak reaches the level below."),
                       analog));
    {
        Row r = slider("Peak LED at", kMinPeakLedDb, 0, [p] { return p->peakLedDb; },
                       [p](double v) { p->peakLedDb = static_cast<int>(v); },
                       [](double v) { return fmt("%.0f dBFS", v); });
        r.visible = analog;
        r.enabled = [p] { return p->peakLed; };
        f.push_back(r);
    }

    // In Kathos Suite these are on the General tab, once for every panel.
    if (!_plugin.hasPanels()) kathos::editor::addInputSection(f, _plugin);

    f.push_back(section("Appearance"));
    f.back().lastColumn = true;
    f.push_back(kathos::editor::appearanceRow(s.appearance));
    f.push_back(kathos::editor::themeRow(s, kathos::editor::themeChoices(kMeterThemes, kMeterThemeMenuOrder),
                                         "A color preset for the levels, the loudness bars, text and background"));
    f.push_back(onlyIf(kathos::editor::textSizeRow(s.textSize, kTextSizes,
                                                   "Readouts, scales, labels and loudness figures."),
                       digital));
    for (int i = 0; i < kColorCount; ++i) f.push_back(colorPair(kColorNames[i], s.light[i], s.dark[i]));
    return f;
}

} // namespace

std::unique_ptr<kathos::Editor> makeMeterEditor(MeterModule& module, MeterMeasurement& measurement, uint32_t width,
                                             uint32_t height) {
    return std::make_unique<MeterEditor>(module, measurement, width, height);
}
