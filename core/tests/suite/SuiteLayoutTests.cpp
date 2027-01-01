//
//  SuiteLayoutTests.cpp
//  kathos-core-tests
//
//  Unit tests for Kathos Suite's panel arrangement: the edits (hide, show, move,
//  swap), the geometry and the stored text.
//

#include <kathos/suite/SuiteLayout.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <utility>

using namespace kathos::suite;

namespace {

// The default without the meter: the scope in the left 30 %, the spectrum
// over the spectrogram in the rest.
Layout threePanels() {
    Layout layout;
    layout.remove(PanelMeter);
    return layout;
}

Rect paneRect(const Layout& layout, int panel, double w = 1000, double h = 600) {
    for (const Layout::Pane& p : layout.arrange(w, h).panes) {
        if (p.panel == panel) return p.rect;
    }
    return {-1, -1, -1, -1};
}

std::map<int, Rect> panesOf(const Layout& layout, double w, double h) {
    std::map<int, Rect> out;
    for (const Layout::Pane& p : layout.arrange(w, h).panes) out[p.panel] = p.rect;
    return out;
}

bool same(const Rect& r, double x, double y, double w, double h) {
    return r.x == x && r.y == y && r.w == w && r.h == h;
}

// Panes and gaps tile the window: no overlap, nothing left over.
void checkTiles(const Layout& layout, double w, double h) {
    const Layout::Arrangement a = layout.arrange(w, h);
    CHECK(a.panes.size() == static_cast<size_t>(layout.count()));
    CHECK(a.dividers.size() + 1 == a.panes.size());
    double area = 0.0;
    for (const Layout::Pane& p : a.panes) {
        CHECK(p.rect.x >= 0.0);
        CHECK(p.rect.y >= 0.0);
        CHECK(p.rect.x + p.rect.w <= w);
        CHECK(p.rect.y + p.rect.h <= h);
        CHECK(p.rect.w == std::round(p.rect.w));
        CHECK(p.rect.h == std::round(p.rect.h));
        area += p.rect.w * p.rect.h;
    }
    for (const Layout::Divider& d : a.dividers) area += d.rect.w * d.rect.h;
    CHECK(area == doctest::Approx(w * h));
    for (size_t i = 0; i < a.panes.size(); ++i) {
        for (size_t j = i + 1; j < a.panes.size(); ++j) {
            const Rect &p = a.panes[i].rect, &q = a.panes[j].rect;
            const bool overlap = p.x < q.x + q.w && q.x < p.x + p.w && p.y < q.y + q.h && q.y < p.y + p.h;
            CHECK_FALSE(overlap);
        }
    }
}

} // namespace

TEST_CASE("SuiteLayout: the default leaves the tuner, the compass and the waveform hidden") {
    const Layout layout;
    CHECK(layout.count() == kPanelCount - 3);
    CHECK_FALSE(layout.contains(PanelTuner));
    CHECK_FALSE(layout.contains(PanelCompass));
    CHECK_FALSE(layout.contains(PanelWaveform));
    // The meter in the right 16 %; in the rest the scope in the left 30 %,
    // beside the spectrum over the spectrogram.
    CHECK(same(paneRect(layout, PanelMeter, 1500, 600), 1260, 0, 240, 600));
    CHECK(same(paneRect(layout, PanelScope, 1500, 600), 0, 0, 377, 600));
    CHECK(same(paneRect(layout, PanelSpectrum, 1500, 600), 378, 0, 881, 300));
    CHECK(same(paneRect(layout, PanelSpectrogram, 1500, 600), 378, 301, 881, 299));
    checkTiles(layout, 1500, 600);
    checkTiles(layout, 1281, 733);

    const Layout three = threePanels();
    CHECK(three.count() == 3);
    CHECK(same(paneRect(three, PanelScope), 0, 0, 300, 600));
    CHECK(same(paneRect(three, PanelSpectrum), 301, 0, 699, 300));
    CHECK(same(paneRect(three, PanelSpectrogram), 301, 301, 699, 299));
    checkTiles(three, 1000, 600);
}

TEST_CASE("SuiteLayout: hiding a panel gives its area to the neighbour") {
    Layout layout = threePanels();
    CHECK(layout.remove(PanelSpectrum));
    CHECK_FALSE(layout.contains(PanelSpectrum));
    CHECK(same(paneRect(layout, PanelSpectrogram), 301, 0, 699, 600));
    CHECK_FALSE(layout.remove(PanelSpectrum));   // already hidden

    CHECK(layout.remove(PanelScope));
    CHECK(same(paneRect(layout, PanelSpectrogram), 0, 0, 1000, 600));
    // The last panel stays.
    CHECK_FALSE(layout.remove(PanelSpectrogram));
    CHECK(layout.count() == 1);
    checkTiles(layout, 1000, 600);
}

TEST_CASE("SuiteLayout: a panel is shown beside another or along an edge") {
    Layout layout = threePanels();
    layout.remove(PanelSpectrum);
    layout.remove(PanelScope);

    CHECK(layout.insert(PanelScope, PanelSpectrogram, Edge::Top));
    CHECK(same(paneRect(layout, PanelScope), 0, 0, 1000, 300));
    CHECK(same(paneRect(layout, PanelSpectrogram), 0, 301, 1000, 299));
    CHECK_FALSE(layout.insert(PanelScope, PanelSpectrogram, Edge::Left));    // already shown
    CHECK_FALSE(layout.insert(PanelSpectrum, PanelSpectrum, Edge::Left));    // target hidden
    CHECK_FALSE(layout.insert(7, PanelScope, Edge::Left));

    // Along the right edge, a third of the width for the third panel.
    CHECK(layout.insertAtEdge(PanelSpectrum, Edge::Right));
    CHECK(same(paneRect(layout, PanelSpectrum), 667, 0, 333, 600));
    CHECK(same(paneRect(layout, PanelScope), 0, 0, 666, 300));
    checkTiles(layout, 1000, 600);
}

TEST_CASE("SuiteLayout: show picks the largest panel and its longer side") {
    Layout layout = threePanels();
    layout.remove(PanelSpectrogram);
    // Scope 300 x 600, spectrum 699 x 600: the spectrum is halved side by side.
    CHECK(layout.show(PanelSpectrogram, 1000, 600));
    CHECK(same(paneRect(layout, PanelSpectrum), 301, 0, 349, 600));
    CHECK(same(paneRect(layout, PanelSpectrogram), 651, 0, 349, 600));
    CHECK_FALSE(layout.show(PanelSpectrogram, 1000, 600));

    layout.remove(PanelSpectrogram);
    // In a tall window it goes below instead.
    CHECK(layout.show(PanelSpectrogram, 600, 1000));
    CHECK(paneRect(layout, PanelSpectrogram, 600, 1000).y > 0);
    checkTiles(layout, 600, 1000);
}

TEST_CASE("SuiteLayout: move and swap") {
    Layout layout = threePanels();
    // The scope goes from the left column to under the spectrogram.
    CHECK(layout.move(PanelScope, PanelSpectrogram, Edge::Bottom));
    CHECK(same(paneRect(layout, PanelSpectrum), 0, 0, 1000, 300));
    CHECK(paneRect(layout, PanelScope).y > paneRect(layout, PanelSpectrogram).y);
    CHECK(layout.count() == 3);
    CHECK_FALSE(layout.move(PanelScope, PanelScope, Edge::Left));

    CHECK(layout.moveToEdge(PanelSpectrum, Edge::Left));
    CHECK(same(paneRect(layout, PanelSpectrum), 0, 0, 333, 600));

    const Rect a = paneRect(layout, PanelSpectrum), b = paneRect(layout, PanelScope);
    CHECK(layout.swap(PanelSpectrum, PanelScope));
    CHECK(same(paneRect(layout, PanelScope), a.x, a.y, a.w, a.h));
    CHECK(same(paneRect(layout, PanelSpectrum), b.x, b.y, b.w, b.h));
    CHECK_FALSE(layout.swap(PanelScope, PanelScope));

    // A hidden panel neither moves nor swaps, and the layout is left alone.
    layout.remove(PanelScope);
    const Layout before = layout;
    CHECK_FALSE(layout.move(PanelScope, PanelSpectrum, Edge::Left));
    CHECK_FALSE(layout.moveToEdge(PanelScope, Edge::Left));
    CHECK_FALSE(layout.swap(PanelScope, PanelSpectrum));
    CHECK(layout == before);

    // The last panel has nowhere to move to.
    layout.remove(PanelSpectrogram);
    CHECK_FALSE(layout.moveToEdge(PanelSpectrum, Edge::Top));
    CHECK(layout.count() == 1);
}

TEST_CASE("SuiteLayout: dividers set the ratios") {
    Layout layout = threePanels();
    const Layout::Arrangement a = layout.arrange(1000, 600);
    REQUIRE(a.dividers.size() == 2);
    // The first is the vertical line right of the scope.
    const Layout::Divider& d = a.dividers[0];
    CHECK(d.sideBySide);
    CHECK(same(d.rect, 300, 0, 1, 600));
    CHECK(d.ratioAt(300.5) == doctest::Approx(0.3).epsilon(0.001));

    layout.setRatio(d.split, d.ratioAt(500.5));
    CHECK(same(paneRect(layout, PanelScope), 0, 0, 500, 600));

    // Dragged past the edge: the panels keep their minimum sizes.
    layout.setRatio(d.split, d.ratioAt(-50));
    CHECK(paneRect(layout, PanelScope).w == kMinPanelWidth);
    layout.setRatio(d.split, d.ratioAt(5000));
    CHECK(paneRect(layout, PanelSpectrum).w == kMinPanelWidth);

    // Not a split: ignored.
    const Layout before = layout;
    layout.setRatio(1, 0.9);
    layout.setRatio(99, 0.9);
    layout.setRatio(d.split, std::nan(""));
    CHECK(layout == before);
}

TEST_CASE("SuiteLayout: a window too small for the minimums shares what there is") {
    const Layout layout = threePanels();
    checkTiles(layout, 200, 100);
    for (const Layout::Pane& p : layout.arrange(200, 100).panes) {
        CHECK(p.rect.w > 0.0);
        CHECK(p.rect.h > 0.0);
    }
    checkTiles(layout, 0, 0);
}

TEST_CASE("SuiteLayout: dividers that all but meet are put in line") {
    const auto rows = [](int top, int bottom) {
        Layout l;
        REQUIRE(l.decode("layout.count=7\nlayout.0.kind=2\nlayout.0.value=5000\nlayout.1.kind=1\nlayout.1.value=" +
                         std::to_string(top) + "\nlayout.2.kind=0\nlayout.2.value=6\nlayout.3.kind=0\nlayout.3.value=1\n" +
                         "layout.4.kind=1\nlayout.4.value=" + std::to_string(bottom) +
                         "\nlayout.5.kind=0\nlayout.5.value=2\nlayout.6.kind=0\nlayout.6.value=0\n"));
        return l;
    };
    const auto upright = [](const Layout& l, double width) {
        std::vector<double> x;
        for (const Layout::Divider& d : l.arrange(width, 1129).dividers) {
            if (d.sideBySide) x.push_back(d.rect.x);
        }
        return x;
    };
    // As it was saved once: 2 points apart.
    Layout l = rows(7308, 7318);
    REQUIRE(upright(l, 1800)[0] != upright(l, 1800)[1]);
    l.straighten(1800, 1129, 6.0);
    CHECK(l == rows(7308, 7308));
    for (const double width : {900.0, 1400.0, 1800.0, 2559.0, 3840.0}) CHECK(upright(l, width)[0] == upright(l, width)[1]);
    // Further apart they were meant to be, and what is in line stays as it is.
    Layout apart = rows(7308, 7400);
    apart.straighten(1800, 1129, 6.0);
    CHECK(apart == rows(7308, 7400));
    Layout same = l;
    same.straighten(1800, 1129, 6.0);
    CHECK(same == l);
    Layout usual;
    usual.straighten(1400, 700, 6.0);
    CHECK(usual == Layout());
    // No window to speak of.
    l.straighten(0, 0, 6.0);

    // A row that starts further in: its own share, for the same place.
    Layout nested = rows(5000, 5000);
    REQUIRE(nested.insert(PanelTuner, PanelSpectrogram, Edge::Left));
    nested.straighten(1801, 1129, 6.0);
    const auto x = upright(nested, 1801);
    CHECK(std::count(x.begin(), x.end(), x[0]) == 2);
}

TEST_CASE("SuiteLayout: text round trip") {
    Layout layout = threePanels();
    layout.move(PanelSpectrogram, PanelScope, Edge::Top);
    layout.setRatio(0, 0.4321);
    const std::string text = layout.encode();

    Layout loaded;
    CHECK_FALSE(loaded == layout);
    CHECK(loaded.decode("other=1\n" + text));
    CHECK(loaded == layout);
    CHECK(loaded.encode() == text);

    Layout one = threePanels();
    one.remove(PanelScope);
    one.remove(PanelSpectrum);
    CHECK(one.encode() == "layout.count=1\nlayout.0.kind=0\nlayout.0.value=2\n");
    CHECK(loaded.decode(one.encode()));
    CHECK(loaded.count() == 1);
}

TEST_CASE("SuiteLayout: broken text is refused and changes nothing") {
    Layout layout = threePanels();
    const Layout before = layout;
    CHECK_FALSE(layout.decode(""));
    CHECK_FALSE(layout.decode("layout.count=0\n"));
    CHECK_FALSE(layout.decode("layout.count=99\n"));
    // A node is missing.
    CHECK_FALSE(layout.decode("layout.count=3\nlayout.0.kind=1\nlayout.0.value=5000\nlayout.1.kind=0\nlayout.1.value=0\n"));
    // A split with one side.
    CHECK_FALSE(layout.decode("layout.count=2\nlayout.0.kind=1\nlayout.0.value=5000\nlayout.1.kind=0\nlayout.1.value=0\n"));
    // Two trees.
    CHECK_FALSE(layout.decode("layout.count=2\nlayout.0.kind=0\nlayout.0.value=0\nlayout.1.kind=0\nlayout.1.value=1\n"));
    // The same panel twice.
    CHECK_FALSE(layout.decode("layout.count=3\nlayout.0.kind=2\nlayout.0.value=5000\nlayout.1.kind=0\nlayout.1.value=1\n"
                              "layout.2.kind=0\nlayout.2.value=1\n"));
    // Unknown panel and kind.
    CHECK_FALSE(layout.decode("layout.count=1\nlayout.0.kind=0\nlayout.0.value=" + std::to_string(kPanelCount) + "\n"));
    CHECK_FALSE(layout.decode("layout.count=1\nlayout.0.kind=5\nlayout.0.value=0\n"));
    CHECK(layout == before);

    // A ratio out of range is pulled back in.
    CHECK(layout.decode("layout.count=3\nlayout.0.kind=1\nlayout.0.value=999999\nlayout.1.kind=0\nlayout.1.value=0\n"
                        "layout.2.kind=0\nlayout.2.value=1\n"));
    CHECK(layout.arrange(1000, 600).panes[1].rect.w == kMinPanelWidth);
}

TEST_CASE("SuiteLayout: the panels hidden at first show, move and round trip like the others") {
    Layout layout;
    REQUIRE(layout.show(PanelTuner, 1500, 600));
    REQUIRE(layout.show(PanelCompass, 1500, 600));
    REQUIRE(layout.show(PanelWaveform, 1500, 600));
    CHECK(layout.count() == kPanelCount);
    CHECK(layout.swap(PanelCompass, PanelSpectrum));
    checkTiles(layout, 1500, 600);
    CHECK(layout.move(PanelTuner, PanelMeter, Edge::Top));
    Layout loaded;
    REQUIRE(loaded.decode(layout.encode()));
    CHECK(loaded == layout);
    CHECK(loaded.contains(PanelTuner));
    // Every panel shown: the tree is as big as it gets.
    CHECK(loaded.decode("layout.count=1\nlayout.0.kind=0\nlayout.0.value=4\n"));
    CHECK(loaded.panels() == std::vector<int>{PanelTuner});
}

TEST_CASE("A panel dropped at a place goes where that place says") {
    Layout layout;   // the scope on the left, the spectrum over the spectrogram, the meter on the right
    constexpr double kW = 1200, kH = 600;
    const auto rects = panesOf(layout, kW, kH);
    const auto middle = [](const Rect& r) { return std::pair{r.x + r.w / 2, r.y + r.h / 2}; };

    // Outside, over itself: nothing.
    CHECK_FALSE(layout.dropped(PanelMeter, -1, 10, kW, kH));
    CHECK_FALSE(layout.dropped(PanelMeter, kW, 10, kW, kH));
    const auto [ownX, ownY] = middle(rects.at(PanelScope));
    CHECK_FALSE(layout.dropped(PanelScope, ownX, ownY, kW, kH));

    // In another's middle they trade places.
    const auto [x, y] = middle(rects.at(PanelSpectrum));
    const auto swapped = layout.dropped(PanelScope, x, y, kW, kH);
    REQUIRE(swapped);
    const auto after = panesOf(*swapped, kW, kH);
    CHECK(after.at(PanelScope).x == rects.at(PanelSpectrum).x);
    CHECK(after.at(PanelSpectrum).x == rects.at(PanelScope).x);

    // Near its lower side it goes below it.
    const Rect& spectrum = rects.at(PanelSpectrum);
    const auto below = layout.dropped(PanelScope, x, spectrum.y + spectrum.h * 0.9, kW, kH);
    REQUIRE(below);
    const auto stacked = panesOf(*below, kW, kH);
    CHECK(stacked.at(PanelScope).y > stacked.at(PanelSpectrum).y);
    CHECK(stacked.at(PanelScope).x == stacked.at(PanelSpectrum).x);

    // At the window's edge it takes the whole edge, unless it has it.
    const auto top = layout.dropped(PanelMeter, kW / 2, 5, kW, kH);
    REQUIRE(top);
    CHECK(panesOf(*top, kW, kH).at(PanelMeter).w == kW);
    CHECK_FALSE(layout.dropped(PanelScope, 5, kH / 2, kW, kH));
}

TEST_CASE("Stacked panels and what follows a spectrogram are found") {
    Layout layout;
    constexpr double kW = 1200, kH = 600;
    const auto columns = stackedColumns(layout.arrange(kW, kH));
    REQUIRE(columns.size() == 1);
    CHECK(columns[0].size() == 2);   // the spectrum and the spectrogram
    CHECK_FALSE(followsSpectrogram(layout.arrange(kW, kH), PanelTuner));
    CHECK(layout.insert(PanelTuner, PanelSpectrogram, Edge::Top));
    CHECK(followsSpectrogram(layout.arrange(kW, kH), PanelTuner));
    CHECK(layout.move(PanelTuner, PanelSpectrogram, Edge::Left));
    CHECK_FALSE(followsSpectrogram(layout.arrange(kW, kH), PanelTuner));
    CHECK(layout.moveToEdge(PanelTuner, Edge::Bottom));   // wider than the spectrogram, and touching it
    CHECK(followsSpectrogram(layout.arrange(kW, kH), PanelTuner));
    // The waveform under the spectrogram, the tuner still at the bottom.
    CHECK_FALSE(followsSpectrogram(layout.arrange(kW, kH), PanelWaveform));
    CHECK(layout.insert(PanelWaveform, PanelSpectrogram, Edge::Bottom));
    CHECK(followsSpectrogram(layout.arrange(kW, kH), PanelWaveform));
    CHECK_FALSE(followsSpectrogram(layout.arrange(kW, kH), PanelTuner));

    // Two rows whose dividers were set by hand to meet: 2 points apart at this
    // width. Far apart they do not count as lined up.
    const auto rows = [](int top, int bottom) {
        Layout l;
        REQUIRE(l.decode("layout.count=7\nlayout.0.kind=2\nlayout.0.value=3000\nlayout.1.kind=1\nlayout.1.value=" +
                         std::to_string(top) + "\nlayout.2.kind=0\nlayout.2.value=6\nlayout.3.kind=0\nlayout.3.value=3\n" +
                         "layout.4.kind=1\nlayout.4.value=" + std::to_string(bottom) +
                         "\nlayout.5.kind=0\nlayout.5.value=2\nlayout.6.kind=0\nlayout.6.value=0\n"));
        return l.arrange(2400, 1200);
    };
    CHECK(followsSpectrogram(rows(4000, 4010), PanelWaveform));
    CHECK(followsSpectrogram(rows(4010, 4000), PanelWaveform));
    CHECK_FALSE(followsSpectrogram(rows(4000, 4200), PanelWaveform));

    // Beside the scope, over a part of the spectrogram: its right end will do for
    // the waveform, not for the tuner. Its left end will not.
    const auto beside = [](int first, int second) {
        Layout l;
        REQUIRE(l.decode("layout.count=5\nlayout.0.kind=2\nlayout.0.value=4000\nlayout.1.kind=1\nlayout.1.value=5000\n"
                         "layout.2.kind=0\nlayout.2.value=" + std::to_string(first) + "\nlayout.3.kind=0\nlayout.3.value=" +
                         std::to_string(second) + "\nlayout.4.kind=0\nlayout.4.value=2\n"));
        return l.arrange(1600, 900);
    };
    CHECK(followsSpectrogram(beside(PanelScope, PanelWaveform), PanelWaveform));
    CHECK_FALSE(followsSpectrogram(beside(PanelWaveform, PanelScope), PanelWaveform));
    CHECK_FALSE(followsSpectrogram(beside(PanelScope, PanelTuner), PanelTuner));
}
