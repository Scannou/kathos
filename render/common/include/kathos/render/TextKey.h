//
//  TextKey.h
//  kathos-render
//
//  What a laid out text is kept by (RecentCache.h), for the canvases. Plain C++.
//

#pragma once

#include "kathos/render/Canvas.h"

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace kathos::ui {

// A text in a font. The colour comes when it is drawn.
struct TextKey {
    std::string text;
    Font font;

    bool operator==(const TextKey&) const = default;
};

inline void mixHash(size_t& hash, size_t more) { hash ^= more + 0x9E3779B97F4A7C15u + (hash << 6) + (hash >> 2); }

struct TextKeyHash {
    size_t operator()(const TextKey& key) const {
        size_t hash = std::hash<std::string>()(key.text);
        mixHash(hash, std::hash<double>()(key.font.size));
        mixHash(hash, std::hash<double>()(key.font.tracking));
        mixHash(hash, static_cast<size_t>(key.font.weight) * 4 + (key.font.tabularDigits ? 2 : 0) + (key.font.monospaced ? 1 : 0));
        return hash;
    }
};

// As many texts as an editor with every panel shows, and room for the numbers
// that change.
constexpr size_t kRecentTexts = 512;

} // namespace kathos::ui
