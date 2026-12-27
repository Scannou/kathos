//
//  CompassPicture.cpp
//  kathos-render
//

#include "kathos/render/CompassPicture.h"

#include <kathos/pitch/Notes.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace kathos::compass {

namespace {

using ui::Canvas;
using ui::Colour;
using ui::Font;
using ui::Point;
using ui::Size;
using ui::Stroke;
using ui::Weight;

constexpr double kPi = 3.14159265358979323846;

// Text centred on a point.
void drawCentred(Canvas& canvas, const std::string& text, Point at, const Font& font, Colour colour) {
    const Size size = Canvas::textSize(text, font);
    canvas.drawText(text, {at.x - size.w / 2, at.y - size.h / 2}, font, colour);
}

// "F♯" / "G♭".
std::string pitchClassName(int pc, pitch::Accidentals accidentals) {
    const pitch::NoteName n = pitch::noteName(60 + pc, accidentals);
    std::string name(1, n.letter);
    if (n.accidental > 0) name += "♯";
    if (n.accidental < 0) name += "♭";
    return name;
}

std::string centsText(double cents) {
    const long c = std::lround(cents);
    if (c == 0) return "0¢";
    return (c > 0 ? "+" : "−") + std::to_string(std::labs(c)) + "¢";
}

// The middle's loudest note and its cents ("avg"), as shares of the inner
// ring's radius: smaller than a chord name, both in the muted text colour,
// so the note does not read as a second tuner beside Kathos Tuner's.
constexpr double kCentreNoteSize = 0.36;
constexpr double kCentreCentsSize = 0.3;
// Never smaller than this (points), and this bright (share of the text
// colour), so the cents stay readable in a small panel.
constexpr double kCentreCentsMinSize = 10.0;
constexpr double kCentreMutedAlpha = 0.65;

struct Wheel {
    Point centre;
    double radius = 0;   // the outer ring
    double inner = 0;    // where the spokes start
    double labelSize = 10;
    double textScale = 1;   // CompassSettings::textSize / 10
    bool valid() const { return radius > 20; }

    explicit Wheel(const CompassPicture& p) {
        const double smaller = std::min(p.size.w, p.size.h);
        textScale = p.settings.textSize / 10.0;
        labelSize = std::clamp(smaller * 0.04, 9.0, 18.0) * textScale;
        const double margin = labelSize * 1.9 + 6;
        centre = {p.size.w / 2, p.size.h / 2};
        radius = std::floor(smaller / 2 - margin);
        // A larger middle for chord names.
        const bool roomy = p.settings.centre == static_cast<int>(Centre::Chord);
        inner = std::round(radius * (roomy ? 0.26 : 0.2));
    }

    // `degrees` clockwise from straight up, `r` from the centre.
    Point polar(double degrees, double r) const {
        const double a = degrees * kPi / 180.0;
        return {centre.x + r * std::sin(a), centre.y - r * std::cos(a)};
    }
};

} // namespace

void drawStill(Canvas& canvas, const CompassPicture& picture) {
    canvas.clear({0, 0, picture.size.w, picture.size.h}, {picture.colours[ColorBackground]});
    const Wheel w(picture);
    if (!w.valid()) return;
    const uint32_t text = picture.colours[ColorText];

    // A faint guide down the middle of each slot: an untilted spoke lies on it.
    for (int slot = 0; slot < kNotes; ++slot) {
        canvas.moveTo(w.polar(slot * 30.0, w.inner));
        canvas.lineTo(w.polar(slot * 30.0, w.radius));
    }
    canvas.stroke({{text, 0.08}});

    // The rings, the slots' edges and their middles.
    canvas.strokeCircle(w.centre, w.radius, {{text, 0.3}});
    canvas.strokeCircle(w.centre, w.inner, {{text, 0.15}});
    for (int slot = 0; slot < kNotes; ++slot) {
        canvas.moveTo(w.polar(slot * 30.0 + 15.0, w.radius - 5));
        canvas.lineTo(w.polar(slot * 30.0 + 15.0, w.radius));
        canvas.moveTo(w.polar(slot * 30.0, w.radius));
        canvas.lineTo(w.polar(slot * 30.0, w.radius + 4));
    }
    canvas.stroke({{text, 0.3}});
}

void drawLive(Canvas& canvas, const CompassPicture& picture, const CompassEngine& engine) {
    const Wheel w(picture);
    if (!w.valid()) return;
    const CompassSettings& s = picture.settings;
    const uint32_t* colours = picture.colours;
    const Chroma& c = engine.chroma();
    const auto order = static_cast<Order>(s.order);
    const auto accidentals = static_cast<pitch::Accidentals>(s.accidentals);
    const uint32_t text = colours[ColorText];

    double length[kNotes];
    int loudest = -1;
    for (int pc = 0; pc < kNotes; ++pc) {
        length[pc] = spokeLength(c.power[pc], c.top, s.rangeDb, s.gateDb);
        if (length[pc] > 0 && (loudest < 0 || c.power[pc] > c.power[loudest])) loudest = pc;
    }
    const auto angle = [&](int pc) { return spokeAngle(pc, c.cents[pc], order, s.leanCents); };
    const auto tip = [&](int pc) { return w.polar(angle(pc), w.inner + length[pc] * (w.radius - w.inner)); };

    // The shape through the tips, in wheel order.
    if (s.outline && loudest >= 0) {
        int bySlot[kNotes];
        for (int pc = 0; pc < kNotes; ++pc) bySlot[slotOf(pc, order)] = pc;
        canvas.moveTo(tip(bySlot[0]));
        for (int slot = 1; slot < kNotes; ++slot) canvas.lineTo(tip(bySlot[slot]));
        canvas.closePath();
        Stroke edge{{colours[ColorNotes], 0.5}};
        edge.join = ui::Join::Round;
        canvas.fillAndStroke({colours[ColorNotes], 0.14}, edge);
    }

    // The spokes, quietest first so the loud ones lie on top.
    int byLevel[kNotes];
    for (int pc = 0; pc < kNotes; ++pc) byLevel[pc] = pc;
    std::sort(byLevel, byLevel + kNotes, [&](int a, int b) { return length[a] < length[b]; });
    const double width = std::max(2.0, w.radius * 0.035);
    for (int pc : byLevel) {
        const double l = length[pc];
        if (l <= 0.002) continue;
        canvas.moveTo(w.polar(angle(pc), w.inner));
        canvas.lineTo(tip(pc));
        canvas.stroke({{pc == loudest ? colours[ColorLoudest] : colours[ColorNotes], 0.3 + 0.7 * l},
                       width * (0.55 + 0.45 * l), ui::Cap::Round});
    }

    // The chord, when the middle shows it and there is one.
    const auto centre = static_cast<Centre>(s.centre);
    const Chord chord = centre == Centre::Chord ? engine.chord() : Chord{};
    bool inChord[kNotes] = {};
    int notes[5];
    const int noteCount = chordNotes(chord, notes);
    for (int i = 0; i < noteCount; ++i) inChord[notes[i]] = true;

    // The names round the outside, brighter as their note is louder; a
    // chord's notes in full.
    const Font nameFont{w.labelSize, Weight::Semibold};
    for (int pc = 0; pc < kNotes; ++pc) {
        const uint32_t colour = pc == loudest ? colours[ColorLoudest] : inChord[pc] ? colours[ColorNotes] : text;
        drawCentred(canvas, pitchClassName(pc, accidentals),
                    w.polar(slotOf(pc, order) * 30.0, w.radius + 6 + w.labelSize * 0.9), nameFont,
                    {colour, inChord[pc] ? 1.0 : 0.35 + 0.65 * length[pc]});
    }

    if (centre == Centre::Nothing || w.inner < 22) return;
    const double room = w.inner * 1.7;
    if (chord.valid()) {
        // The name, as large as fits across the middle.
        const std::string name = chordName(chord, [&](int pc) { return pitchClassName(pc, accidentals); });
        Font font{std::round(w.inner * 0.55), Weight::Semibold};
        const double nameWidth = Canvas::textSize(name, font).w;
        if (nameWidth > room) font.size = std::max(7.0, std::floor(font.size * room / nameWidth));
        drawCentred(canvas, name, w.centre, font, {colours[ColorLoudest]});
        return;
    }
    // The loudest note and its cents, small and muted alike: the cents are
    // the loudness-weighted average of every peak with that name in every
    // octave, not one note's tuning (Kathos Tuner measures that), so they
    // are labelled "avg" and kept quiet. Quieter still when standing in for
    // a chord.
    if (loudest >= 0) {
        const Font noteFont{std::round(w.inner * kCentreNoteSize * w.textScale)};
        Font centsFont{std::max(kCentreCentsMinSize * w.textScale, std::round(w.inner * kCentreCentsSize * w.textScale)),
                       Weight::Regular, true};
        // Within the hub: a large text size in a small wheel shrinks to fit.
        const std::string cents = centsText(c.cents[loudest]) + " avg";
        const double centsWidth = Canvas::textSize(cents, centsFont).w;
        if (centsWidth > room) centsFont.size = std::max(6.0, std::floor(centsFont.size * room / centsWidth));
        const Colour muted{text, kCentreMutedAlpha * (centre == Centre::Chord ? 0.5 : 0.75)};
        drawCentred(canvas, pitchClassName(loudest, accidentals), {w.centre.x, w.centre.y - w.inner * 0.14}, noteFont, muted);
        drawCentred(canvas, cents, {w.centre.x, w.centre.y + w.inner * 0.38}, centsFont, muted);
    }
}

} // namespace kathos::compass
