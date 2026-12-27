//
//  FrequencyText.h
//  kathos-render
//
//  Frequencies as text, the same in Kathos Analyzer and Kathos Spectrogram.
//  Plain C++.
//

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace kathos::ui {

// `value` as printf's `format` for one double has it, whatever the C locale
// (a host can change it).
inline std::string printed(const char* format, double value) {
    char text[64];
    std::snprintf(text, sizeof text, format, value);
    std::string s(text);
    std::replace(s.begin(), s.end(), ',', '.');
    return s;
}

// Compact 3-significant-digit frequency in the style of hardware analyzers:
// 21.5, 147, 1k14, 12k5, 20k.
inline std::string compactHz(double f) {
    if (f <= 0) return "0";
    const int digits = static_cast<int>(std::floor(std::log10(f))) + 1;
    const double scale = std::pow(10.0, 3 - digits);
    f = std::round(f * scale) / scale;

    const bool kilo = f >= 1000.0;
    const double v = kilo ? f / 1000.0 : f;
    std::string s = printed(v >= 100 ? "%.0f" : v >= 10 ? "%.1f" : "%.2f", v);
    const size_t point = s.find('.');
    if (point != std::string::npos) {
        s.erase(s.find_last_not_of('0') + 1);
        if (s.size() == point + 1) s.pop_back();
    }
    if (!kilo) return s;
    if (point < s.size()) s[point] = 'k';
    else s += 'k';
    return s;
}

} // namespace kathos::ui
