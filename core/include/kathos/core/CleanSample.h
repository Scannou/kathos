//
//  CleanSample.h
//  kathos-core
//
//  Samples beyond +60 dBFS, NaN or infinite come from a broken plugin
//  upstream and read as silence. One of them would otherwise stay in every
//  recursive filter, average or envelope that takes it in.
//

#pragma once

#include <cmath>

namespace kathos {

inline float cleanSample(float v) {
    return std::fabs(v) <= 1000.0f ? v : 0.0f;
}

} // namespace kathos
