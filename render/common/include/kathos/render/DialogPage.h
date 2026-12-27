//
//  DialogPage.h
//  kathos-render
//
//  A small dialog drawn through the canvas: a question, a message, a name to
//  type or the About box. Plain C++.
//

#pragma once

#include "kathos/render/Controls.h"
#include "kathos/render/Page.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace kathos::ui {

struct Dialog {
    std::string title;
    std::string text;                   // lines apart by '\n'
    std::vector<std::string> buttons;   // from the right; the first is Enter's
    size_t escape = 0;                  // the button that Escape presses
    bool mark = false;                  // the Kathos mark over the title, all centred
    std::string link = {};              // a web address under the text; empty for none
    bool field = false;                 // something to type
};

class DialogPage final : public Page {
public:
    // `brand`: the theme's main colour. `answered` gets the button's index and
    // what was typed; the window closes after it.
    DialogPage(PageHost& host, Dialog dialog, Colour brand,
               std::function<void(size_t button, const std::string& typed)> answered);

    // The size that shows all of it.
    static Size fittingSize(const Dialog& dialog);
    // The window is up: typing can start.
    void shown();

    void setSize(Size size) override;
    void draw(Canvas& canvas, bool dark) override;
    void press(Point at) override;
    void release(Point at) override;
    void hover(std::optional<Point> at) override;
    bool overLink() const override { return _hovered == kLink; }
    void accept() override { answer(0); }
    void cancel() override { answer(static_cast<int>(_dialog.escape)); }

private:
    static constexpr int kNothing = -1, kLink = -2;   // else a button's index

    // Where everything goes in a window of `size`.
    struct Layout {
        Rect mark, title, text, link, field;
        std::vector<Rect> buttons;
        std::vector<std::string> lines;
        double height = 0.0;
    };
    static Layout layoutOf(const Dialog& dialog, double width);

    int at(Point p) const;
    void answer(int button);

    PageHost& _host;
    Dialog _dialog;
    Colour _brand;
    std::function<void(size_t, const std::string&)> _answered;
    Size _size;
    Layout _layout;
    std::string _typed;
    int _hovered = kNothing, _pressed = kNothing;
};

} // namespace kathos::ui
