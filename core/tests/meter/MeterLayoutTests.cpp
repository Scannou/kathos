//
//  MeterLayoutTests.cpp
//  kathos-core-tests (ported from foo_jl_levelmeter_mac)
//
//  Placement of the digital meter's parts across panel sizes.
//

#include "../TestHarness.h"
#include <kathos/meter/MeterLayout.h>

#include <cmath>
#include <string>
#include <vector>

using namespace kathos;
using namespace kathos::meter_layout;

namespace {

bool inside(const Rect &r, double w, double h) {
    return r.empty() || (r.x >= -0.5 && r.y >= -0.5 && r.maxX() <= w + 0.5 && r.maxY() <= h + 0.5);
}

bool overlaps(const Rect &a, const Rect &b) {
    if (a.empty() || b.empty()) return false;
    return a.x < b.maxX() - 0.5 && b.x < a.maxX() - 0.5 && a.y < b.maxY() - 0.5 && b.y < a.maxY() - 0.5;
}

Input input(double w, double h, meter::Orientation o = meter::Orientation::Auto) {
    Input in;
    in.width = w;
    in.height = h;
    in.orientation = o;
    return in;
}

void checkSane(const Input &in, const char *what) {
    g_context = std::string(what) + " " + std::to_string((int)in.width) + "x" + std::to_string((int)in.height);
    const Result r = layout(in);
    std::vector<Rect> parts;
    for (int i = 0; i < BarCount; ++i) parts.push_back(r.bar[i]);
    parts.push_back(r.scale);
    parts.push_back(r.loudnessScale);
    // In the large form `stats` is the click area around the figures' parts.
    if (r.figures != Figures::Full) parts.push_back(r.stats);
    parts.push_back(r.correlation);
    parts.push_back(r.balance);
    parts.push_back(r.psr);
    parts.push_back(r.history);
    for (const Rect &h : r.header) parts.push_back(h);
    for (const Rect &h : r.columnHeader) parts.push_back(h);
    for (const Rect &g : r.grid) parts.push_back(g);
    parts.push_back(r.integrated);
    parts.push_back(r.reset);
    for (const Rect &c : r.clip) parts.push_back(c);
    bool allInside = true, noOverlap = true;
    for (size_t i = 0; i < parts.size(); ++i) {
        if (!inside(parts[i], in.width, in.height)) allInside = false;
        for (size_t j = i + 1; j < parts.size(); ++j) {
            if (overlaps(parts[i], parts[j])) noOverlap = false;
        }
    }
    for (int i = 0; i < BarCount; ++i) {
        if (!inside(r.readout[i], in.width, in.height)) allInside = false;
    }
    EXPECT(allInside, "every part inside the panel");
    EXPECT(noOverlap, "bars, scales and figures do not overlap");
    EXPECT(!r.bar[BarL].empty() && !r.bar[BarR].empty(), "level bars always present");
}

void testSizes() {
    const double sizes[][2] = { {260, 420}, {120, 200}, {60, 120}, {760, 104}, {400, 40}, {1200, 60},
                                {300, 300}, {180, 600}, {900, 220}, {1400, 150}, {1400, 162}, {1400, 260}, {320, 900} };
    for (double text : { 0.9, 1.0, 1.4 }) {
        for (const auto &s : sizes) {
            Input a = input(s[0], s[1]), v = input(s[0], s[1], meter::Orientation::Vertical),
                  h = input(s[0], s[1], meter::Orientation::Horizontal);
            a.text = v.text = h.text = text;
            checkSane(a, "auto");
            checkSane(v, "vertical");
            checkSane(h, "horizontal");
            // With each way of showing the loudness.
            for (int choice = 1; choice < 8; ++choice) {
                for (Input in : { v, h }) {
                    in.compact = (choice & 1) != 0;
                    in.elapsed = (choice & 2) != 0;
                    in.history = (choice & 4) == 0;
                    checkSane(in, "loudness figures");
                }
            }
        }
    }
}

void testTextSize() {
    g_context = "text size";
    // Wide enough that both sizes keep the large figures.
    Input small = input(400, 600, meter::Orientation::Vertical), large = input(400, 600, meter::Orientation::Vertical);
    large.text = 1.4;
    const Result a = layout(small), b = layout(large);
    EXPECT(b.m.readoutHeight > a.m.readoutHeight, "readouts grow with the text");
    EXPECT(b.scale.w > a.scale.w, "scale column grows with the text");
    EXPECT(b.bar[BarL].h < a.bar[BarL].h, "bigger text leaves the bars less height");
    EXPECT(b.stats.h > a.stats.h, "stats rows grow with the text");
    Input huge = input(260, 420);
    huge.text = 10.0;
    EXPECT(layout(huge).m.text <= 2.0, "text scale is capped");
}

void testOrientation() {
    g_context = "auto orientation";
    EXPECT(layout(input(200, 400)).vertical, "tall panel is vertical");
    EXPECT(!layout(input(800, 100)).vertical, "wide panel is horizontal");
    EXPECT(layout(input(300, 300)).vertical, "square panel stays upright");
    EXPECT(!layout(input(300, 300, meter::Orientation::Horizontal)).vertical, "forced horizontal");
}

void testHorizontalReadoutHeaders() {
    for (double text : { 0.5, 0.9, 1.0, 1.4, 2.0 }) {
        for (double h = 40; h <= 300; h += 1) {
            g_context = "horizontal readout headers text=" + std::to_string(text) +
                        " height=" + std::to_string((int)h);
            Input in = input(760, h, meter::Orientation::Horizontal);
            in.text = text;
            const Result r = layout(in);
            const bool loudNumbers = !r.readout[BarM].empty() && !r.readout[BarS].empty();
            EXPECT(r.columnHeader[1].empty() || loudNumbers,
                   "NOW is drawn only with MOM and ST numbers");
        }
    }
}

void testDegrade() {
    g_context = "full vertical";
    Result full = layout(input(260, 420));
    EXPECT(!full.bar[BarM].empty(), "loudness bars");
    EXPECT(!full.stats.empty(), "stats");
    EXPECT(!full.correlation.empty() && !full.balance.empty(), "stereo bars");
    EXPECT(full.statsTwoColumns, "two stat columns");

    g_context = "short vertical";
    Result shortV = layout(input(260, 150, meter::Orientation::Vertical));
    EXPECT(shortV.correlation.empty(), "stereo dropped first");
    EXPECT(shortV.bar[BarL].h >= 60.0, "bars keep their minimum length");

    g_context = "narrow vertical";
    Result narrow = layout(input(50, 300, meter::Orientation::Vertical));
    EXPECT(narrow.bar[BarM].empty(), "loudness bars dropped when too narrow");

    g_context = "horizontal stats";
    EXPECT(!layout(input(760, 104)).stats.empty(), "wide horizontal shows stats");
    EXPECT(layout(input(300, 104, meter::Orientation::Horizontal)).stats.empty(), "short horizontal drops stats");

    g_context = "switches";
    Input off = input(260, 420);
    off.loudness = false;
    off.correlation = false;
    off.balance = false;
    off.readouts = false;
    Result bare = layout(off);
    EXPECT(bare.bar[BarM].empty() && bare.stats.empty() && bare.correlation.empty(), "sections off");
    EXPECT(bare.readout[BarL].empty(), "readouts off");

    g_context = "stereo rows";
    Input corrOnly = input(260, 420);
    corrOnly.balance = false;
    Result c = layout(corrOnly);
    EXPECT(!c.correlation.empty() && c.balance.empty(), "correlation alone");
    Input balOnly = input(260, 420);
    balOnly.correlation = false;
    Result b = layout(balOnly);
    EXPECT(b.correlation.empty() && !b.balance.empty(), "balance alone");
    EXPECT(b.bar[BarL].h > full.bar[BarL].h, "one stereo row leaves the bars more room");
    Input wideBal = input(760, 104);
    wideBal.correlation = false;
    EXPECT(!layout(wideBal).balance.empty(), "horizontal: balance alone in the side column");

    g_context = "horizontal side column";
    for (const double h : { 104.0, 140.0, 170.0 }) {
        const Result hz = layout(input(760, h));
        const double top = hz.header[0].empty() ? hz.bar[BarL].y : hz.header[0].y;
        EXPECT(std::abs(hz.stats.y - top) < 0.5, "figures start level with the bars' first row");
        EXPECT(!hz.divider.empty() && hz.divider.maxX() <= hz.stats.x && hz.divider.x >= hz.clip[0].maxX(),
               "divider between the clip lights and the figures");
        EXPECT(hz.scale.h >= 16.0, "scale row has room for ticks above and below the numbers");
    }
    EXPECT(layout(input(300, 104, meter::Orientation::Horizontal)).divider.empty(), "no divider without a side column");

    g_context = "horizontal short";
    const Result thin = layout(input(600, 60));
    EXPECT(thin.scale.h < 16.0, "short panel tightens the scale row");
    EXPECT(thin.readout[BarM].empty() && thin.readout[BarS].empty(), "M and S numbers drop rather than overlap");
    EXPECT(!thin.readout[BarL].empty(), "L and R numbers stay");

    g_context = "stereo drop order";
    // Whatever the height, balance never stays when correlation has gone.
    bool order = true, someOne = false;
    for (double h = 100; h <= 700; h += 2) {
        const Result v = layout(input(260, h, meter::Orientation::Vertical));
        if (v.correlation.empty() && !v.balance.empty()) order = false;
        if (!v.correlation.empty() && v.balance.empty()) someOne = true;
    }
    EXPECT(order, "balance dropped before correlation");
    EXPECT(someOne, "some height shows correlation alone");

    g_context = "empty panel";
    Result none = layout(input(0, 0));
    EXPECT(none.bar[BarL].empty(), "nothing in a zero panel");
}

void testCompactReadouts() {
    struct Case { double w, h, text; bool correlation, balance; } cases[] = {
        { 1800, 120, 1.2, false, true }, { 1800, 125, 1.2, false, true },
        { 1800, 140, 1.2, false, true }, { 760, 145, 1.0, true, true }
    };
    for (const auto &c : cases) {
        g_context = "compact readouts " + std::to_string((int)c.w) + "x" + std::to_string((int)c.h);
        Input in = input(c.w, c.h, meter::Orientation::Horizontal);
        in.text = c.text; in.correlation = c.correlation; in.balance = c.balance;
        const Result r = layout(in);
        EXPECT(r.figures == Figures::Compact, "compact figures");
        EXPECT(!r.readout[BarM].empty() && !r.readout[BarS].empty(), "MOM and ST values stay in compact layout");
        EXPECT(r.columnHeader[1].empty() || (!r.readout[BarM].empty() && !r.readout[BarS].empty()),
               "NOW header only with MOM and ST values");
    }
}

void testHistoryLayout() {
    bool sawPsr = false, sawHistory = false;
    for (double h = 100; h <= 400; h += 5) {
        g_context = "history layout height=" + std::to_string((int)h);
        Input in = input(1800, h, meter::Orientation::Horizontal);
        in.text = 1.2;
        in.correlation = false;
        in.balance = true;
        const Result r = layout(in);
        if (!r.psr.empty()) {
            sawPsr = true;
            const Rect *anchor = !r.balance.empty() ? &r.balance
                                  : !r.correlation.empty() ? &r.correlation : &r.stats;
            EXPECT(r.psr.y >= anchor->maxY(), "PSR is below the existing figures");
            EXPECT(r.psr.w == r.balance.w || r.balance.empty(), "PSR uses the figures column width");
        }
        if (!r.history.empty()) {
            sawHistory = true;
            const bool beside = r.figures == Figures::Full;
            EXPECT(beside || !r.psr.empty(), "under small figures the trace follows PSR");
            EXPECT(r.history.w >= (beside ? 80.0 : 120.0), "trace minimum width");
            EXPECT(r.history.h >= 38.0 && r.history.h <= 62.0, "trace height");
            EXPECT(beside ? r.history.x >= r.integrated.maxX() && r.history.maxY() <= r.grid[0].y
                          : r.history.y >= r.psr.maxY(),
                   "trace is beside the large number, or below PSR");
            EXPECT(r.historyPlot.y > r.history.y && r.historyPlot.maxY() <= r.history.maxY() + 0.01 && r.historyPlot.h >= 20.0,
                   "its name above it");
            EXPECT(r.history.maxY() <= h, "trace stays inside the panel");
        }
    }
    EXPECT(sawPsr, "compact panels get a PSR row in spare space");
    EXPECT(sawHistory, "taller compact panels get the trace");

    g_context = "history and figures as set";
    for (const auto o : { meter::Orientation::Horizontal, meter::Orientation::Vertical }) {
        const bool horizontal = o == meter::Orientation::Horizontal;
        Input in = horizontal ? input(1400, 162, o) : input(300, 620, o);
        const Result large = layout(in);
        EXPECT(large.figures == Figures::Full && !large.history.empty(), "the trace beside the large number");
        EXPECT(large.reset.empty() && large.elapsed.empty(), "no button without the time");
        in.history = false;
        const Result plain = layout(in);
        EXPECT(plain.history.empty() && plain.historyPlot.empty(), "no trace");
        EXPECT(plain.grid[2].y == large.grid[2].y && plain.correlation.y == large.correlation.y, "nothing else moves");
        in.history = true;
        in.elapsed = true;
        const Result timed = layout(in);
        EXPECT(!timed.reset.empty() && !timed.elapsed.empty(), "the time and its button");
        EXPECT(timed.history.empty() || timed.history.maxX() <= timed.elapsed.x, "beside them");
        in.elapsed = false;
        in.compact = true;
        const Result small = layout(in);
        EXPECT(small.figures == Figures::Compact, "small figures by choice");
        EXPECT(!horizontal || small.history.w * small.historyPlot.h > large.history.w * large.historyPlot.h, "a larger trace");
    }

    g_context = "history hidden in a short compact panel";
    Input compact = input(1800, 120, meter::Orientation::Horizontal);
    compact.text = 1.2;
    compact.correlation = false;
    compact.balance = true;
    EXPECT(layout(compact).history.empty(), "no trace when the spare block is too short");

    g_context = "history hidden below minimum width";
    Input narrow = input(130, 900, meter::Orientation::Vertical);
    EXPECT(layout(narrow).history.empty(), "narrow panels keep only the row");
}

} // namespace

void testRedesign() {
    g_context = "mockup horizontal 1200x220";
    Input timed = input(1200, 220);
    timed.elapsed = true;
    const Result h = layout(timed);
    EXPECT(!h.vertical, "horizontal");
    EXPECT(!h.header[0].empty() && !h.header[1].empty(), "both group headers");
    EXPECT(!h.columnHeader[0].empty() && !h.columnHeader[1].empty(), "HOLD and NOW");
    EXPECT(h.figures == Figures::Full, "large figures");
    EXPECT(!h.reset.empty() && !h.loudnessScale.empty(), "reset button and LUFS scale");
    EXPECT(h.loudnessScale.y > h.bar[BarS].maxY(), "LUFS scale under ST");
    EXPECT(h.bar[BarM].y - h.bar[BarR].maxY() >= 12.0, "gap between the groups");

    g_context = "mockup vertical 320x600";
    const Result v = layout(input(320, 600));
    EXPECT(v.vertical, "vertical");
    EXPECT(!v.header[0].empty() && !v.header[1].empty(), "both group headers");
    EXPECT(v.figures == Figures::Full, "large figures");
    EXPECT(v.clip[0].y > v.readout[BarL].maxY() - 0.5 && v.clip[0].maxY() <= v.bar[BarL].y + 0.5, "pips under the readouts");
    EXPECT(v.loudnessScale.x >= v.bar[BarS].maxX(), "LUFS scale right of ST");
    EXPECT(v.divider.y > v.label[BarL].maxY() && v.stats.y > v.divider.y, "figures under a divider");

    g_context = "short horizontal";
    const Result s = layout(input(365, 85, meter::Orientation::Horizontal));
    EXPECT(s.header[0].empty(), "headers dropped first");
    EXPECT(!s.label[BarM].empty() && s.label[BarM].maxY() <= s.label[BarS].y + 0.5, "MOM and ST names do not overlap");
}

// The divider goes where it is dragged; what is shown stays the same.
void testDraggedDivider() {
    for (double text : { 0.9, 1.0, 1.4 }) {
        for (double h : { 100.0, 145.0, 185.0, 223.0, 300.0 }) {
            for (double w : { 300.0, 460.0, 600.0, 760.0, 1400.0, 2560.0 }) {
                Input in = input(w, h, meter::Orientation::Horizontal);
                in.text = text;
                const Result natural = layout(in);
                for (double wanted : { 1.0, 230.0, 262.0, 400.0, 4000.0 }) {
                    g_context = "divider text=" + std::to_string(text) + " " + std::to_string((int)w) + "x" +
                                std::to_string((int)h) + " figures=" + std::to_string((int)wanted);
                    in.figuresWidth = wanted;
                    checkSane(in, "dragged divider");
                    const Result r = layout(in);
                    EXPECT(r.figures == natural.figures, "the same figures");
                    EXPECT(r.divider.empty() == natural.divider.empty(), "the same column");
                    EXPECT(r.readout[BarL].empty() == natural.readout[BarL].empty(), "the same numbers");
                    EXPECT(r.correlation.empty() == natural.correlation.empty(), "the same rows");
                    if (natural.divider.empty()) continue;
                    EXPECT(r.figuresSize >= r.minFiguresSize && r.figuresSize <= r.maxFiguresSize, "within bounds");
                    if (wanted >= r.minFiguresSize && wanted <= r.maxFiguresSize) {
                        EXPECT_FLOAT_EQ(r.figuresSize, wanted, "as wide as asked for");
                    }
                    const double moved = natural.divider.x - r.divider.x, grown = r.figuresSize - natural.figuresSize;
                    EXPECT(std::fabs(moved - grown) <= 1.0, "the divider moves with the mouse");
                    EXPECT(std::fabs((natural.bar[BarL].w - r.bar[BarL].w) - grown) < 0.01, "the bars give or take it");
                }
            }
        }
    }
}

// Vertical, the divider goes up from where it is: the bars give the room, and
// PSR and the trace come into it.
void testDraggedDividerVertical() {
    bool sawTrace = false;
    for (double text : { 0.9, 1.0, 1.4 }) {
        for (double h : { 150.0, 260.0, 420.0, 600.0, 1100.0 }) {
            for (double w : { 60.0, 130.0, 200.0, 320.0, 460.0 }) {
                Input in = input(w, h, meter::Orientation::Vertical);
                in.text = text;
                const Result natural = layout(in);
                double lastTrace = 0.0;
                for (double wanted : { 1.0, 150.0, 200.0, 260.0, 340.0, 4000.0 }) {
                    in.figuresHeight = wanted;
                    checkSane(in, "vertical dragged divider");
                    const Result r = layout(in);
                    g_context = "vertical divider text=" + std::to_string(text) + " " + std::to_string((int)w) + "x" +
                                std::to_string((int)h) + " figures=" + std::to_string((int)wanted);
                    EXPECT(r.figures == natural.figures, "the same figures");
                    EXPECT(r.divider.empty() == natural.divider.empty(), "the same divider");
                    EXPECT(r.correlation.empty() == natural.correlation.empty(), "the same rows");
                    EXPECT(r.readout[BarL].empty() == natural.readout[BarL].empty(), "the same numbers");
                    if (natural.figures == Figures::None) {
                        EXPECT(r.maxFiguresSize <= r.minFiguresSize, "nothing to drag");
                        continue;
                    }
                    EXPECT(r.figuresSize >= r.minFiguresSize && r.figuresSize <= r.maxFiguresSize, "within bounds");
                    if (wanted >= r.minFiguresSize && wanted <= r.maxFiguresSize) {
                        EXPECT_FLOAT_EQ(r.figuresSize, wanted, "as high as asked for");
                    }
                    const double moved = natural.divider.y - r.divider.y, grown = r.figuresSize - natural.figuresSize;
                    EXPECT(std::fabs(moved - grown) <= 1.0, "the divider moves with the mouse");
                    EXPECT(std::fabs((natural.bar[BarL].h - r.bar[BarL].h) - grown) < 0.01, "the bars give it");
                    EXPECT(r.bar[BarL].h >= std::min(natural.bar[BarL].h, 60.0) - 0.01, "the bars keep their minimum");
                    EXPECT(r.history.h >= lastTrace, "more room makes the trace higher");
                    lastTrace = r.history.h;
                    if (!r.history.empty()) sawTrace = true;
                }
                // The width dragged in a horizontal panel means nothing here.
                in.figuresHeight = 0;
                in.figuresWidth = 400;
                EXPECT_FLOAT_EQ(layout(in).divider.y, natural.divider.y, "its own setting");
            }
        }
    }
    EXPECT(sawTrace, "the trace shows in a vertical panel");
}

TEST_CASE("Meter layout: sizes") { testSizes(); }
TEST_CASE("Meter layout: horizontal readout headers") { testHorizontalReadoutHeaders(); }
TEST_CASE("Meter layout: redesign") { testRedesign(); }
TEST_CASE("Meter layout: text size") { testTextSize(); }
TEST_CASE("Meter layout: orientation") { testOrientation(); }
TEST_CASE("Meter layout: degrade") { testDegrade(); }
TEST_CASE("Meter layout: compact readouts") { testCompactReadouts(); }
TEST_CASE("Meter layout: dragged divider") { testDraggedDivider(); }
TEST_CASE("Meter layout: dragged divider, vertical") { testDraggedDividerVertical(); }
TEST_CASE("Meter layout: history") { testHistoryLayout(); }
