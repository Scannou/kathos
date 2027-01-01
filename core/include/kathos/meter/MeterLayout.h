//
//  MeterLayout.h
//  kathos-core (ported from foo_jl_levelmeter_mac)
//
//  Places the digital meter's parts in the panel. Top-left origin, points.
//
//  Two groups of bars, each with a small header: PEAK (L, dB scale, R) and
//  LOUDNESS (MOM, ST, LUFS scale), then the figures: integrated loudness,
//  LRA / TP MAX / PLR, and the correlation and balance rows. Horizontal
//  panels put the figures in a column on the right, vertical ones below the
//  bars. The divider before them can be dragged in both.
//
//  Small panels give parts up in a fixed order so the level bars always get
//  the room: the large figures shrink to the compact two-row form (or are that
//  by choice, with a higher loudness trace under them), then the
//  headers, the stereo rows (balance first), the figures, the LUFS scale and
//  the readouts go. Pure C++, no SDK.
//

#pragma once

#include "kathos/meter/DisplaySettings.h"

namespace kathos::meter_layout {

struct Rect {
    double x = 0, y = 0, w = 0, h = 0;
    bool empty() const { return w <= 0 || h <= 0; }
    double maxX() const { return x + w; }
    double maxY() const { return y + h; }
};

enum BarIndex { BarL = 0, BarR = 1, BarM = 2, BarS = 3, BarCount = 4 };

struct Input {
    double width = 0;
    double height = 0;
    meter::Orientation orientation = meter::Orientation::Auto;
    bool readouts = true;
    bool loudness = true;
    bool correlation = true;
    bool balance = true;
    bool history = true;      // the trace of the last 60 s, where there is room
    bool compact = false;     // small figures also where the large ones have room
    bool elapsed = false;     // measurement time, with a button to start it again
    double text = 1.0;        // text size relative to the default (10 pt setting)
    // The figures as the user dragged the divider before them; 0: automatic.
    double figuresWidth = 0;    // horizontal: their column
    double figuresHeight = 0;   // vertical: from under the divider's gap to the bottom
};

// Sizes of the parts that hold text; they grow with the text size.
struct Metrics {
    double text = 1.0;
    double headerHeight = 12.0;    // group header row
    double readoutHeight = 16.0;
    double readoutWidth = 46.0;    // horizontal: the number column
    double labelSize = 13.0;       // row / column names
    double rowLabelWidth = 30.0;   // horizontal: "MOM"
    double scaleWidth = 30.0;      // vertical scale column
    double scaleHeight = 16.0;     // horizontal scale row: labels between ticks
    double statsRow = 14.0;        // compact figures row
    double historyName = 12.0;     // the trace's name above it
    double stereoRow = 14.0;       // one stereo row
    double statsWidth = 200.0;     // horizontal compact figures column
    double fullWidth = 250.0;      // horizontal large figures column
    double integratedHeight = 50.0;   // "INTEGRATED" and its large number
    double gridHeight = 32.0;      // LRA / TP MAX / PLR: name and number

    static Metrics forText(double t) {
        t = t < 0.5 ? 0.5 : (t > 2.0 ? 2.0 : t);
        Metrics m;
        m.text = t;
        double *all[] = { &m.headerHeight, &m.readoutHeight, &m.readoutWidth, &m.labelSize, &m.rowLabelWidth,
                          &m.scaleWidth, &m.scaleHeight, &m.statsRow, &m.historyName, &m.stereoRow, &m.statsWidth,
                          &m.fullWidth, &m.integratedHeight, &m.gridHeight };
        for (double *v : all) *v *= t;
        return m;
    }
};

enum class Figures {
    None,
    Compact,   // two rows: I and LRA, TP and PLR
    Full,      // large integrated number, LRA / TP MAX / PLR grid
};

struct Result {
    bool vertical = true;
    Rect bar[BarCount];       // MOM and ST empty without loudness
    Rect readout[BarCount];   // number for each bar
    Rect label[BarCount];     // "L" "R" "MOM" "ST"
    Rect clip[2];             // clip pips for L and R
    Rect scale;               // level scale (between L and R)
    Rect loudnessScale;       // LUFS scale: beside ST (vertical), under ST (horizontal)
    Rect scaleUnit[2];        // vertical: "dB" under the level scale, "LUFS" under the LUFS scale
    Rect header[2];           // group headers: level, loudness
    Rect columnHeader[2];     // horizontal: "HOLD", "NOW" over the numbers

    Figures figures = Figures::None;
    Rect stats;               // the whole figures block (click: reset loudness)
    bool statsTwoColumns = true;   // compact form
    Rect integrated;          // full form: "INTEGRATED" and the number
    Rect elapsed;             // full form, if asked for: measurement time, beside ...
    Rect reset;               // ... the reset button
    Rect grid[3];             // full form: LRA, TP MAX, PLR
    Rect correlation;         // whole row: name, bar, value
    Rect balance;
    Rect psr;                 // optional row in the space below BAL
    Rect history;             // optional 60 s short-term trace: below PSR, or beside the large number
    Rect historyPlot;         // in it, below its name
    Rect divider;             // line between the bars and the figures
    // With figures behind a divider: how wide they are (vertical: how high), and
    // can be made here.
    double figuresSize = 0, minFiguresSize = 0, maxFiguresSize = 0;
    Metrics m;                // the text-dependent sizes used
};

// Fixed sizes (the text-dependent ones are in Metrics).
constexpr double kPad = 6.0;
constexpr double kMaxBarWidth = 40.0;     // vertical bars
constexpr double kMaxBarHeight = 22.0;    // horizontal level bars
constexpr double kPipLong = 16.0;         // clip pip: along the readout
constexpr double kPipShort = 6.0;

Result layout(const Input &in);

} // namespace kathos::meter_layout
