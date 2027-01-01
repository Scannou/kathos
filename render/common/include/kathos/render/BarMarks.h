//
//  BarMarks.h
//  kathos-render
//
//  The host's bars and beats in a picture that scrolls (Kathos Waveform, Kathos
//  Spectrogram): how strong a line is, and the numbers that move along with the
//  bars. The lines themselves are drawn into the columns. Plain C++.
//

#pragma once

#include "kathos/render/Canvas.h"

#include <kathos/core/SongTimeline.h>

#include <cstdint>
#include <deque>
#include <string>

namespace kathos::ui {

// How much of the line's colour covers the picture.
inline double lineShare(BeatLines::Line::Kind kind) {
    return kind == BeatLines::Line::Bar ? 0.5 : kind == BeatLines::Line::Beat ? 0.18 : 0.0;
}

// From a number to its line, and to the plot's edge.
constexpr double kBarNumberGap = 3.0;

class BarNumbers {
public:
    struct Number {
        int64_t column = 0;   // the one its line is in
        std::string text;
    };

    void add(int64_t column, int64_t bar) { _numbers.push_back({column, std::to_string(bar)}); }
    // Drop those before `column`; returns how many, from the front.
    size_t dropBefore(int64_t column) {
        size_t dropped = 0;
        for (; !_numbers.empty() && _numbers.front().column < column; ++dropped) _numbers.pop_front();
        return dropped;
    }
    void clear() { _numbers.clear(); }

    // Oldest first.
    const std::deque<Number>& all() const { return _numbers; }

private:
    std::deque<Number> _numbers;
};

// A number on a backing, to be read over the picture: its size with that, and
// drawn from its top left corner (y downwards).
inline Size barNumberSize(const std::string& text, const Font& font) {
    const Size size = Canvas::textSize(text, font);
    return {size.w + 4.0, size.h};
}
inline void drawBarNumber(Canvas& canvas, const std::string& text, Point corner, const Font& font, Colour ink, Colour background) {
    const Size size = barNumberSize(text, font);
    canvas.addRoundedRect({corner.x, corner.y, size.w, size.h}, 2.0);
    canvas.fill(withAlpha(background, 0.7));
    canvas.drawText(text, {corner.x + 2.0, corner.y}, font, ink);
}

} // namespace kathos::ui
