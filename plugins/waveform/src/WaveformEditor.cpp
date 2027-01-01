//
//  WaveformEditor.cpp
//  kathos-waveform
//
//  Owns the waveform's view and engine. On every display frame it feeds the
//  engine the audio of the columns the display clock has passed, one after the
//  other, so column spacing does not depend on frame timing. Also describes the
//  settings page, the factory presets and the waveform's own right-click items.
//

#include "WaveformEditor.h"

#include <kathos/core/AudioRing.h>
#include <kathos/core/AutoTop.h>
#include <kathos/plugin/AnalyzerEditor.h>
#include <kathos/render/WaveformView.h>
#include <kathos/spectrogram/ColumnPacer.h>
#include <kathos/waveform/WaveformEngine.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <vector>

namespace {

using namespace kathos::waveform;
using kathos::editor::fmt;
using kathos::spectrogram::ColumnPacer;
using kathos::ui::Form;

constexpr const char* kDescription = "Scrolling waveform, in one color or colored by frequency";

std::vector<std::pair<std::string, WaveformSettings>> factoryPresets() {
    std::vector<std::pair<std::string, WaveformSettings>> out;
    out.emplace_back("Default", WaveformSettings{});

    WaveformSettings solid;
    solid.fill = FillSolid;
    solid.brightness = 100;   // no shade of it has any white
    out.emplace_back("Solid", solid);

    WaveformSettings bands = solid;
    bands.colorMode = ColorBands;
    out.emplace_back("Solid, by frequency", bands);

    WaveformSettings glow;
    glow.fill = FillGlow;
    out.emplace_back("Glow", glow);

    WaveformSettings layers;
    layers.colorMode = ColorBands;
    layers.fill = FillLayers;
    layers.brightness = 100;
    out.emplace_back("Layers, by frequency", layers);

    WaveformSettings sides;
    sides.channels = ChannelsMidSide;
    out.emplace_back("Mid and side", sides);

    WaveformSettings quiet;
    quiet.levelScale = ScaleDecibels;
    out.emplace_back("Quiet detail (dB)", quiet);

    WaveformSettings follows;
    follows.autoGain = true;
    out.emplace_back("Auto gain", follows);

    WaveformSettings headroom;
    headroom.topDb = 6;
    out.emplace_back("Headroom above 0 dBFS", headroom);

    WaveformSettings transients;
    transients.scrollSpeed = 240;
    transients.channels = ChannelsMid;
    out.emplace_back("Fast transients", transients);

    WaveformSettings overview;
    overview.scrollSpeed = 15;
    overview.channels = ChannelsMid;
    out.emplace_back("Overview", overview);
    return out;
}

class WaveformEditor final : public kathos::editor::AnalyzerEditor<WaveformSettings, WaveformView> {
public:
    WaveformEditor(WaveformModule& module, uint32_t width, uint32_t height)
        : AnalyzerEditor(module, width, height, "Waveform", kDescription), _pacer(module.ring().readEnd()), _lines(module.plugin().song()) {
        apply();
    }
    ~WaveformEditor() override { close(); }

private:
    Presets factoryPresets() const override { return ::factoryPresets(); }

    void apply() override {
        applyLook(_settings.light[ColorWave], _settings.dark[ColorWave]);
        _view.applySettings(_settings);
        // Auto gain starts from the Top level setting when it is switched on.
        if (_settings.autoGain) {
            _autoTop.configure(autoTopSettings(_settings, _view.secondsShown()));
            if (!_autoTopOn) _autoTop.reset(static_cast<float>(_settings.topDb));
            _view.setTopDb(_autoTop.topDb());
            _view.flush();   // no frame does it while the picture rests
        }
        _autoTopOn = _settings.autoGain;
    }

    void resume() override { _pacer.restart(); }
    void placeToolbar() override { keepToolbarLeftOf(_view.plotInsetRight()); }

    kathos::ui::Menu menuItems() override {
        return {
            kathos::ui::menuLine(),
            choice("Left and Right", &WaveformSettings::channels, ChannelsLeftRight),
            choice("Mid and Side", &WaveformSettings::channels, ChannelsMidSide),
            choice("Mid (Mono)", &WaveformSettings::channels, ChannelsMid),
            kathos::ui::menuLine(),
            {"Color by Frequency", [this] { toggleBands(); }, _settings.colorMode == ColorBands},
            kathos::ui::menuLine(),
            choice("Solid", &WaveformSettings::fill, FillSolid),
            choice("Glow", &WaveformSettings::fill, FillGlow),
            choice("Layers", &WaveformSettings::fill, FillLayers),
        };
    }

    void toggleBands() {
        _settings.colorMode = _settings.colorMode == ColorBands ? ColorSingle : ColorBands;
        editedInView();
    }

    Form buildForm() override;

    // The frames [from, end) of the stream into _lr. Those from before it began,
    // or already overwritten, are silent.
    void readAudio(int64_t from, int64_t end) {
        _lr.assign(static_cast<size_t>(end - from) * 2, 0.0f);
        const int64_t first = std::max<int64_t>(from, 0);
        if (first >= end) return;
        _module.ring().copy(static_cast<uint64_t>(first), static_cast<size_t>(end - first), _lr.data() + (first - from) * 2);
        const float gain = _plugin.analysisGain();
        if (gain != 1.0f) {
            for (float& x : _lr) x *= gain;
        }
    }

    // Columns sit on a fixed time grid (one per device pixel of travel). Frozen,
    // or the host stopped processing: the picture holds, and continues from "now"
    // afterwards.
    void tick(double now) override {
        _view.lineUp();
        const double sampleRate = _module.sampleRate();
        const auto state = _pacer.frame(now, _module.ring().readEnd(), sampleRate, _plugin.frozen());
        if (state != ColumnPacer::State::Runs) {
            // At rest the picture sits on whole pixels, not between two.
            if (state == ColumnPacer::State::Stops) _view.flush(0.0);
            return;
        }

        _engine.configure(engineSettings(_settings), sampleRate);
        const double hop = 1.0 / _view.columnsPerSecond();
        const auto hopFrames = std::max<int64_t>(1, std::llround(hop * sampleRate));
        const auto delay = static_cast<int64_t>(std::llround(_view.delay() * sampleRate));
        float loudest = -std::numeric_limits<float>::infinity();
        int drawn = 0;
        _pacer.columns(hop, [&](int64_t due) {
            const int64_t end = due - delay;
            // A gap, or another delay: the column does not follow the last one.
            if (end < _end || end - _end > 2 * hopFrames) {
                _engine.reset();
                _end = end - hopFrames;
            }
            readAudio(_end, end);
            Column column = _engine.process(_lr.data(), static_cast<size_t>(end - _end));
            column.line = _lines.shown(_lines.in(_end, end), _view.pointsPerSecond() / sampleRate);
            _end = end;
            _view.append(column);
            loudest = std::max(loudest, peakDb(column, laneCount(_settings.channels)));
            ++drawn;
        });
        if (_autoTopOn && drawn > 0) {
            _autoTop.configure(autoTopSettings(_settings, _view.secondsShown()));   // the plot may have another width
            _view.setTopDb(_autoTop.process(loudest, drawn * hop));
        }
        _view.setSong(_lines.plays());
        // Every frame, so the sub-column phase keeps the picture moving evenly.
        _view.flush(_pacer.phase(hop));
    }

    WaveformEngine _engine;
    ColumnPacer _pacer;
    kathos::BeatLines _lines;
    kathos::AutoTop _autoTop;   // the top level while auto gain is on
    bool _autoTopOn = false;
    std::vector<float> _lr;   // the audio of one column, interleaved L/R
    int64_t _end = 0;         // where the newest column's audio ends in the stream
};

Form WaveformEditor::buildForm() {
    using namespace kathos::ui;
    WaveformSettings& s = _settings;
    WaveformSettings* p = &s;
    Form f;

    f.push_back(section("Display"));
    f.push_back(popup("Channels",
                      {{"Left and right", ChannelsLeftRight},
                       {"Mid and side", ChannelsMidSide},
                       {"Mid (L + R)", ChannelsMid},
                       {"Left", ChannelsLeft},
                       {"Right", ChannelsRight},
                       {"Side (L − R)", ChannelsSide}},
                      [p] { return p->channels; }, [p](int v) { p->channels = v; },
                      "Mid is what is left in mono; side shows only what differs between left and right. Changing it "
                      "clears the picture."));
    {
        std::vector<std::pair<std::string, int>> speeds;
        for (int speed : kScrollSpeeds) speeds.emplace_back(std::to_string(speed) + " pt/s", speed);
        f.push_back(popup("Scroll speed", speeds, [p] { return p->scrollSpeed; }, [p](int v) { p->scrollSpeed = v; },
                          std::string("Faster shows less time across the view, in finer detail.") +
                              (_plugin.hasPanels() ? " Right above or below a Spectrogram that scrolls sideways, the "
                                                     "waveform takes that one's speed, so that both show the same moment "
                                                     "in the same place."
                                                   : "")));
    }

    f.push_back(section("Levels"));
    f.push_back(popup("Scale", {{"Linear", ScaleLinear}, {"Decibels", ScaleDecibels}}, [p] { return p->levelScale; },
                      [p](int v) { p->levelScale = v; },
                      "Linear shows the wave's true shape. Decibels makes room for quiet parts: tails, noise, breaths."));
    f.push_back(checkbox("Auto gain", [p] { return p->autoGain; }, [p](bool v) { p->autoGain = v; },
                         "The top level follows the loudest peaks, so that quiet and loud material both fill the lanes: "
                         "up at once when a peak nears the edge, down only once nothing louder is in view. The "
                         "levels shown stay exact, for the scale moves with it, and the whole wave is redrawn to it. It "
                         "stays at 0 dBFS or below."));
    {
        Row r = checkbox("Show AUTO tag", [p] { return p->showAutoTag; }, [p](bool v) { p->showAutoTag = v; },
                         "A small AUTO in the corner of the plot while auto gain moves the scale");
        r.enabled = [p] { return p->autoGain; };
        f.push_back(r);
    }
    {
        std::vector<std::pair<std::string, int>> levels;
        for (int db : kTopLevels) levels.emplace_back((db > 0 ? "+" : db < 0 ? "−" : "") + std::to_string(std::abs(db)) + " dBFS", db);
        Row r = popup("Top level", levels, [p] { return p->topDb; }, [p](int v) { p->topDb = v; },
                      "The level at a lane's edge. Lower it to magnify quiet material, raise it to see how far a "
                      "signal goes over 0 dBFS.");
        r.enabled = [p] { return !p->autoGain; };
        f.push_back(r);
    }
    {
        Row r = slider("Range", kMinRangeDb, kMaxRangeDb, [p] { return p->rangeDb; },
                       [p](double v) { p->rangeDb = static_cast<int>(v); }, [](double v) { return fmt("%.0f dB", v); },
                       "From a lane's edge to its middle, in the decibel scale");
        r.enabled = [p] { return p->levelScale == ScaleDecibels; };
        f.push_back(r);
    }
    {
        Row r = checkbox("Show RMS level", [p] { return p->showRms; }, [p](bool v) { p->showRms = v; },
                         "The wave is brighter inside its RMS level, about how loud it sounds, than in the peaks "
                         "beyond it. Where its fill is solid; a glow always follows that level.");
        r.enabled = [p] { return p->fill == FillSolid; };
        f.push_back(r);
    }
    f.push_back(checkbox("Mark full scale", [p] { return p->markOver; }, [p](bool v) { p->markOver = v; },
                         "A mark at the lane's edge where the signal clips (3 samples in a row at 0 dBFS, as in Kathos "
                         "Meter), and what goes over 0 dBFS in the same color."));

    f.push_back(section("Labels"));
    if (!_plugin.isApp()) f.push_back(kathos::editor::beatLinesRow(s.beatLines));
    f.push_back(checkbox("Show levels", [p] { return p->showLevels; }, [p](bool v) { p->showLevels = v; },
                         "dBFS right of the plot"));
    f.push_back(checkbox("Show times", [p] { return p->showTimes; }, [p](bool v) { p->showTimes = v; },
                         "How long ago, below the plot"));
    f.push_back(checkbox("Show channel names", [p] { return p->showNames; }, [p](bool v) { p->showNames = v; }));

    // In Kathos Suite these are on the General tab, once for every panel.
    if (!_plugin.hasPanels()) kathos::editor::addInputSection(f, _plugin);

    f.push_back(section("Appearance"));
    f.back().lastColumn = true;
    f.push_back(kathos::editor::appearanceRow(s.appearance));
    f.push_back(kathos::editor::textSizeRow(s.textSize, kTextSizes, "The levels, times and channel names"));
    f.push_back(kathos::editor::themeRow(s,
                                         kathos::editor::themeChoices(waveformThemes(), kathos::meter::kMeterThemeMenuOrder),
                                         "A color preset for the wave, the frequency bands, text and background"));
    f.push_back(popup("Color", {{"One color", ColorSingle}, {"By frequency", ColorBands}}, [p] { return p->colorMode; },
                      [p](int v) { p->colorMode = v; },
                      "By frequency: each moment in the color of what dominates it, lows, mids or highs, so that a kick, "
                      "a voice and a hi-hat look different."));
    f.push_back(popup("Fill", {{"Layers", FillLayers}, {"Solid", FillSolid}, {"Glow", FillGlow}}, [p] { return p->fill; },
                      [p](int v) { p->fill = v; },
                      "Layers draws the lows, mids and highs as waves of their own, one inside the other: in their "
                      "colors, or in shades of the one. Glow is brightest in the middle and fades towards the peaks."));
    f.push_back(slider("Brightness", kMinBrightness, 100, [p] { return p->brightness; },
                       [p](double v) { p->brightness = static_cast<int>(v); }, [](double v) { return fmt("%.0f %%", v); },
                       "Of the wave. Lower it where the middle of the layers or of a glow is too bright beside the other "
                       "analyzers."));
    const auto bands = [p] { return p->colorMode == ColorBands || p->fill == FillLayers; };
    {
        Row low = number("Lows below (Hz)", kMinLowHz, kMaxLowHz, [p] { return p->lowHz; }, [p](int v) { p->lowHz = v; });
        low.enabled = bands;
        f.push_back(low);
        Row high = number("Highs above (Hz)", kMinHighHz, kMaxHighHz, [p] { return p->highHz; }, [p](int v) { p->highHz = v; });
        high.enabled = bands;
        f.push_back(high);
    }
    f.push_back(slider("Grid opacity", 0, 100, [p] { return p->gridOpacity; },
                       [p](double v) { p->gridOpacity = static_cast<int>(v); }, [](double v) { return fmt("%.0f %%", v); },
                       "Lines at the labelled levels and times; 0 % hides them"));
    for (int i = 0; i < kColorCount; ++i) f.push_back(colorPair(kColorNames[i], s.light[i], s.dark[i]));
    return f;
}

} // namespace

std::unique_ptr<kathos::Editor> makeWaveformEditor(WaveformModule& module, uint32_t width, uint32_t height) {
    return std::make_unique<WaveformEditor>(module, width, height);
}
