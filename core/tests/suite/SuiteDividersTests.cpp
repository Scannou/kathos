//
//  SuiteDividersTests.cpp
//  kathos-core-tests
//
//  Dragging Kathos Suite's dividers: snapping, and a whole line after a rest.
//

#include <kathos/suite/SuiteDividers.h>

#include <doctest/doctest.h>

#include <cmath>
#include <string>

using namespace kathos::suite;

namespace {

constexpr double kW = 1200, kH = 800;

// The waveform and the scope over the spectrogram and the analyzer, as the
// presets for a whole screen have them, each row with a divider of its own.
Layout rows(int top, int bottom) {
    Layout l;
    REQUIRE(l.decode("layout.count=7\nlayout.0.kind=2\nlayout.0.value=5000\nlayout.1.kind=1\nlayout.1.value=" + std::to_string(top) +
                     "\nlayout.2.kind=0\nlayout.2.value=6\nlayout.3.kind=0\nlayout.3.value=1\nlayout.4.kind=1\nlayout.4.value=" +
                     std::to_string(bottom) + "\nlayout.5.kind=0\nlayout.5.value=2\nlayout.6.kind=0\nlayout.6.value=0\n"));
    return l;
}

// The two dividers between left and right, in rows().
std::pair<size_t, size_t> upright(const SuiteDividers& d) {
    std::vector<size_t> found;
    for (size_t i = 0; i < d.bars().size(); ++i) {
        if (d.bars()[i].sideBySide && !d.bars()[i].inner) found.push_back(i);
    }
    REQUIRE(found.size() == 2);
    return {found[0], found[1]};
}

double middleAfter(const Layout& layout, size_t bar) {
    const Layout::Divider d = layout.arrange(kW, kH).dividers.at(bar);
    return d.sideBySide ? d.rect.x + d.rect.w / 2.0 : d.rect.y + d.rect.h / 2.0;
}

} // namespace

TEST_CASE("Suite dividers: one alone, and into line with the next") {
    SuiteDividers d;
    d.show(rows(5000, 6000), kW, kH, {});
    const auto [top, bottom] = upright(d);
    const double other = d.bars()[bottom].middle();
    d.take(top, d.bars()[top].middle() + 2.0);   // taken a little beside its middle
    const auto far = d.drag(d.bars()[top].middle() + 2.0 + 50.0);
    REQUIRE(far.layout);
    CHECK(middleAfter(*far.layout, top) == doctest::Approx(d.bars()[top].middle() + 50.0).epsilon(0.001));
    CHECK(middleAfter(*far.layout, bottom) == other);
    for (const double off : {-5.0, 0.0, 5.5}) {
        const auto snap = d.drag(other + 2.0 + off);
        REQUIRE(snap.layout);
        CHECK(middleAfter(*snap.layout, top) == other);
    }
    const auto past = d.drag(other + 2.0 + 9.0);
    REQUIRE(past.layout);
    CHECK(std::fabs(middleAfter(*past.layout, top) - (other + 9.0)) <= 0.5);
    // Nothing more once it is let go, nor without a place.
    CHECK_FALSE(d.drag(std::nan("")).layout);
    d.letGo();
    CHECK_FALSE(d.drag(300.0).layout);
}

TEST_CASE("Suite dividers: a rest takes the whole line") {
    SuiteDividers d;
    d.show(rows(5000, 5050), kW, kH, {});   // 6 points apart
    const auto [top, bottom] = upright(d);
    CHECK(d.lineOf(top) == std::vector<size_t>{top, bottom});
    CHECK_FALSE(d.hover(top, 10.0));
    CHECK(d.resting());
    CHECK_FALSE(d.tick(12.9));
    CHECK(d.lit().empty());
    CHECK(d.tick(13.0));
    CHECK(d.lit() == std::vector<size_t>{top, bottom});
    // Across to the other row: it stays lit.
    CHECK_FALSE(d.hover(std::nullopt, 14.0));
    CHECK_FALSE(d.tick(14.2));
    CHECK_FALSE(d.hover(bottom, 14.25));
    CHECK_FALSE(d.tick(16.0));
    CHECK(d.lit().size() == 2);

    const double from = d.bars()[bottom].middle();
    d.take(bottom, from);
    const auto move = d.drag(from - 120.0);
    REQUIRE(move.layout);
    CHECK(middleAfter(*move.layout, top) == middleAfter(*move.layout, bottom));
    CHECK(std::fabs(middleAfter(*move.layout, bottom) - (from - 120.0)) <= 0.5);
    // Still held as the new arrangement shows; out once let go.
    d.show(*move.layout, kW, kH, {});
    CHECK(d.held());
    CHECK(d.drag(from - 200.0).layout);
    CHECK(d.letGo());
    CHECK(d.lit().empty());
    CHECK_FALSE(d.resting());
}

TEST_CASE("Suite dividers: without the rest only the one moves, and the light goes out") {
    SuiteDividers d;
    d.show(rows(5000, 5000), kW, kH, {});
    const auto [top, bottom] = upright(d);
    d.hover(top, 0.0);
    d.tick(2.0);
    d.take(top, d.bars()[top].middle());
    const auto move = d.drag(d.bars()[top].middle() + 100.0);
    REQUIRE(move.layout);
    CHECK(middleAfter(*move.layout, bottom) == d.bars()[bottom].middle());
    d.letGo();

    d.hover(top, 20.0);
    CHECK(d.tick(23.5));
    d.hover(std::nullopt, 24.0);
    CHECK_FALSE(d.tick(24.1));
    CHECK(d.tick(24.4));
    CHECK(d.lit().empty());
    // Far apart they are no line, and one alone does not light up.
    d.show(rows(4000, 6000), kW, kH, {});
    d.hover(upright(d).first, 30.0);
    CHECK_FALSE(d.tick(40.0));
    CHECK(d.lit().empty());
}

TEST_CASE("Suite dividers: a line stops together") {
    SuiteDividers d;
    // Narrow on the left below: the panel there is at its minimum first.
    Layout l = rows(5000, 5000);
    REQUIRE(l.insert(PanelTuner, PanelSpectrogram, Edge::Left));
    d.show(l, kW, kH, {});
    std::vector<size_t> line;
    for (size_t i = 0; i < d.bars().size(); ++i) {
        if (d.bars()[i].sideBySide && d.lineOf(i).size() == 2) line = d.lineOf(i);
    }
    REQUIRE(line.size() == 2);
    d.hover(line[0], 0.0);
    REQUIRE(d.tick(3.0));
    d.take(line[0], d.bars()[line[0]].middle());
    const auto move = d.drag(50.0);
    REQUIRE(move.layout);
    CHECK(middleAfter(*move.layout, line[0]) == middleAfter(*move.layout, line[1]));
    CHECK(middleAfter(*move.layout, line[0]) >= 2 * kMinPanelWidth);
}

TEST_CASE("Suite dividers: a panel's own divider is one of them") {
    Layout l = rows(7000, 7000);
    REQUIRE(l.insertAtEdge(PanelMeter, Edge::Top));
    double meterH = 0;
    for (const auto& p : l.arrange(kW, kH).panes) {
        if (p.panel == PanelMeter) meterH = p.rect.h;
    }
    SuiteDividers d;
    d.show(l, kW, kH, {{PanelMeter, true, {845.0, 0.0, 1.0, meterH}, 700.0, 950.0}});
    const size_t inner = d.bars().size() - 1;
    REQUIRE(d.bars()[inner].inner);
    const auto line = d.lineOf(inner);
    CHECK(line.size() == 3);   // through all three rows

    // Alone it snaps to the panels' dividers, which stay.
    d.take(inner, 845.5);
    double below = 0;
    for (const size_t i : line) {
        if (i != inner) below = d.bars()[i].middle();
    }
    const auto snap = d.drag(below + 4.0);
    CHECK_FALSE(snap.layout);
    REQUIRE(snap.inner.size() == 1);
    CHECK(snap.inner[0] == std::pair<int, double>{PanelMeter, below});
    d.letGo();

    // All three, no further than the panel lets its own go.
    d.hover(line[0], 0.0);
    REQUIRE(d.tick(3.0));
    d.take(line[0], d.bars()[line[0]].middle());
    const auto move = d.drag(500.0);
    REQUIRE(move.layout);
    REQUIRE(move.inner.size() == 1);
    CHECK(std::fabs(move.inner[0].second - 700.0) <= 0.5);
    for (const size_t i : line) {
        if (i != inner) CHECK(std::fabs(middleAfter(*move.layout, i) - 700.0) <= 0.5);
    }
    // The panel has no room for its own any more: the others stay held.
    d.show(*move.layout, kW, kH, {});
    CHECK(d.held());
    CHECK(d.heldPanels().empty());
    CHECK(d.lit().size() == 2);
    CHECK(d.drag(650.0).layout);
    // It is back.
    d.show(*move.layout, kW, kH, {{PanelMeter, true, {700.0, 0.0, 1.0, meterH}, 600.0, 950.0}});
    CHECK(d.drag(650.0).inner.empty());
    // A panel gone: what was held means nothing any more.
    d.show(rows(7000, 7000), kW, kH, {});
    CHECK_FALSE(d.held());
    CHECK(d.lit().empty());
}
