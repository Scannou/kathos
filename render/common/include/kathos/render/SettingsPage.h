//
//  SettingsPage.h
//  kathos-render
//
//  A settings page drawn through the canvas, in the likeness of the Mac's
//  KathosSettingsPanel: a header with the Kathos lockup, the plugin's name and
//  version, a Presets button and Done, and below it the rows of a Form in a
//  scrolling view: a card per section, in up to three columns as the width
//  allows, each row with its label above the control and its help text below.
//  Every edit goes through the row's callbacks, then onChange, then the page
//  re-reads the values. Plain C++.
//

#pragma once

#include "kathos/render/Controls.h"
#include "kathos/render/Form.h"
#include "kathos/render/Menu.h"
#include "kathos/render/Page.h"

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace kathos::ui {

class SettingsPage final : public Page {
public:
    // `title` is the plugin's name after the brand ("Analyzer"), `version` "0.1.0".
    SettingsPage(PageHost& host, std::string title, std::string version);

    // After any row's set.
    std::function<void()> onChange;
    // The lockup was clicked.
    std::function<void()> onAbout;
    // The menu the Presets button shows, built each time it is pressed.
    std::function<Menu()> presetMenu;

    // A bar of tabs over the page, which is one of several in its window; none
    // with fewer than two.
    struct Tabs {
        std::vector<std::string> titles;
        size_t selected = 0;
        std::function<void(size_t)> choose;
    };
    void setTabs(Tabs tabs);

    // The rows. They are kept, and read again by reload().
    void setForm(Form form);
    void reload();
    // The theme's main color per appearance (ARGB): the lockup's, and that of
    // what is on.
    void setBrand(uint32_t light, uint32_t dark);

    // The height with nothing to scroll at `width`.
    double fittingHeight(double width);

    void setSize(Size size) override;
    void draw(Canvas& canvas, bool dark) override;
    void press(Point at) override;
    void drag(Point at) override;
    void release(Point at) override;
    void hover(std::optional<Point> at) override;
    bool overLink() const override { return _hovered.kind == Target::Kind::Logo; }
    void scroll(double points) override;
    void accept() override { _host.close(); }
    void cancel() override { _host.close(); }

private:
    // What the mouse can be on.
    struct Target {
        enum class Kind { None, Tab, Logo, Presets, Done, Row, LightWell, DarkWell, ScrollBar };
        Kind kind = Kind::None;
        size_t row = 0;   // or the tab

        bool operator==(const Target&) const = default;
    };

    // Where a row goes, from its card's top left corner. Parts it does not have
    // are empty.
    struct PlacedRow {
        size_t row = 0;
        Rect label, value, control, light, dark;
        std::vector<std::string> help;
        Point helpAt;
        Rect hit;   // what a click on the row's control may be on
    };
    struct PlacedCard {
        Rect box;   // in the document, which the page scrolls
        std::string heading;
        bool lastColumn = false;
        std::vector<PlacedRow> rows;
    };
    struct Document {
        std::vector<PlacedCard> cards;
        double height = 0.0;
    };

    const Row& rowOf(size_t i) const { return _form[i]; }
    bool rowEnabled(size_t i) const { return !_form[i].enabled || _form[i].enabled(); }
    bool rowShown(size_t i) const { return !_form[i].visible || _form[i].visible(); }

    // The rows of the section that starts at `i`, `inner` wide; moves `i` on to
    // the next one.
    PlacedCard placeCard(size_t& i, double inner) const;
    double placeRow(PlacedRow& placed, double top, double inner) const;
    const std::vector<std::string>& wrapped(const std::string& text, double width) const;
    Document placeDocument(double width) const;
    void layout();
    double tabBarHeight() const;
    // Where the rows start, under the header.
    double bodyTop() const;
    double viewHeight() const;
    double maxScroll() const;
    Rect scrollThumb() const;

    Target at(Point p) const;
    ControlState stateOf(const Target& target, bool isEnabled = true) const;
    // A row's or a well's box on the page.
    Rect boxOf(const Target& target) const;
    void act(const Target& target);
    void slide(Point p);
    void edited();
    void editNumber(size_t row);
    void pickColour(const Target& target);

    void drawTabs(Canvas& canvas, const PageColours& colours) const;
    void drawHeader(Canvas& canvas, const PageColours& colours, Colour brand) const;
    void drawCard(Canvas& canvas, const PlacedCard& card, const PageColours& colours) const;
    void drawRow(Canvas& canvas, const PlacedRow& placed, const PageColours& colours) const;

    PageHost& _host;
    std::string _title, _version;
    Tabs _tabs;
    std::vector<Rect> _tabBoxes;
    Form _form;
    uint32_t _brandLight = 0xFF1B8A3A, _brandDark = 0xFF4CFF7C;

    Size _size;
    Document _document;
    struct WrappedText {
        double width = -1.0;
        std::vector<std::string> lines;
    };
    mutable std::map<std::string, WrappedText> _wrapped;   // the help texts
    Rect _logo, _presets, _done;   // in the header
    double _scroll = 0.0;

    Target _hovered, _pressed;
    std::optional<Point> _mouse;
    double _grabbed = 0.0;   // how far down the scroll bar's thumb it was taken
};

} // namespace kathos::ui
