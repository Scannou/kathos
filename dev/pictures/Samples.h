//
//  Samples.h
//  kathos-pictures
//
//  A few pictures of each analyzer drawn straight through a Canvas, without a
//  view: the same on every system, to compare its canvas with the Mac's.
//  Plain C++.
//

#pragma once

#include <kathos/render/Canvas.h>

#include <functional>
#include <string>

namespace pictures {

struct Sample {
    std::string name;
    kathos::ui::Size size;
    bool up;   // y grows upwards
    std::function<void(kathos::ui::Canvas& canvas)> draw;
};

// One after the other; what a sample shows lives only during its call.
void samples(const std::function<void(const Sample& sample)>& take);

} // namespace pictures
