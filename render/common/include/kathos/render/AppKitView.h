//
//  AppKitView.h
//  kathos-render
//
//  An analyzer's KathosAnimatedView as the editors take their view, for those
//  whose view is not plain C++. Objective-C++ only.
//

#pragma once

#import "kathos/render/AnimatedView.h"

#include "kathos/render/Canvas.h"

namespace kathos::ui {

template <class View>
class AppKitView {
public:
    explicit AppKitView(Size size) : _view([[View alloc] initWithFrame:NSMakeRect(0, 0, size.w, size.h)]) {}

    View* get() const { return _view; }
    void* native() const { return (__bridge void*)_view; }

private:
    View* _view;
};

} // namespace kathos::ui
