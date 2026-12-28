//
//  PresetMenu.cpp
//  kathos-render
//

#include "kathos/render/PresetMenu.h"

#include <system_error>
#include <utility>

namespace kathos::ui {

namespace {

// What the items work with, for as long as one of them is there.
struct Context {
    PresetSource source;
    std::shared_ptr<PresetDialogs> dialogs;

    void apply(const std::string& name) const {
        if (const auto text = source.store.load(name)) source.apply(*text);
        else dialogs->tellFailure("The preset could not be read.");
    }

    void save(const std::string& name, const std::string& text) const {
        if (!source.store.save(name, text)) dialogs->tellFailure("The preset could not be saved.");
    }

    void saveDefault() const {
        if (!source.store.saveDefault(source.currentText())) dialogs->tellFailure("The default could not be saved.");
    }

    void showFolder() const {
        std::error_code ec;
        std::filesystem::create_directories(source.store.presetDir(), ec);
        dialogs->showFolder(source.store.presetDir());
    }
};

using Shared = std::shared_ptr<const Context>;

void askAndSave(const Shared& c) {
    c->dialogs->askName([c](const std::string& typed) {
        const std::string name = PresetStore::cleanName(typed);
        if (name.empty()) return;
        const std::string text = c->source.currentText();
        if (!c->source.store.exists(name)) {
            c->save(name, text);
            return;
        }
        c->dialogs->confirm("Replace “" + name + "”?", "A preset with this name already exists.", "Replace",
                            [c, name, text] { c->save(name, text); });
    });
}

void askAndDelete(const Shared& c, const std::string& name) {
    c->dialogs->confirm("Delete “" + name + "”?", "This cannot be undone.", "Delete",
                        [c, name] { c->source.store.remove(name); });
}

} // namespace

Menu presetMenu(const PresetSource& source, std::shared_ptr<PresetDialogs> dialogs) {
    const Shared c = std::make_shared<const Context>(Context{source, std::move(dialogs)});
    Menu menu, remove;

    menu.push_back(menuHeading("Factory"));
    for (const auto& [name, text] : source.factory) {
        menu.push_back({name, [c, t = text] { c->source.apply(t); }});
    }

    menu.push_back(menuLine());
    menu.push_back(menuHeading("User"));
    for (const std::string& name : source.store.names()) {
        menu.push_back({name, [c, name] { c->apply(name); }});
        remove.push_back({name, [c, name] { askAndDelete(c, name); }});
    }
    if (remove.empty()) menu.push_back(menuHeading("No saved presets"));

    menu.push_back(menuLine());
    menu.push_back({"Save Preset…", [c] { askAndSave(c); }});
    const bool any = !remove.empty();
    menu.push_back(submenu("Delete Preset", std::move(remove), any));
    menu.push_back({"Show Presets in " + c->dialogs->fileManager(), [c] { c->showFolder(); }});

    menu.push_back(menuLine());
    menu.push_back({"Use Current Settings for New Instances", [c] { c->saveDefault(); }});
    menu.push_back({"Reset New Instances to Factory Settings", [c] { c->source.store.clearDefault(); }, false,
                    source.store.hasDefault()});
    return menu;
}

} // namespace kathos::ui
