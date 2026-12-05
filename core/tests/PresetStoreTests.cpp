//
//  PresetStoreTests.cpp
//  kathos-core-tests
//

#include <kathos/core/PresetStore.h>

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <random>
#include <string>

namespace fs = std::filesystem;
using kathos::PresetStore;

namespace {

// A fresh folder under the system temp dir, removed afterwards.
struct TempDir {
    fs::path path;
    TempDir() {
        std::random_device rd;
        path = fs::temp_directory_path() / ("kathos-presets-" + std::to_string(rd()));
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

} // namespace

TEST_CASE("Presets save, list, load and delete") {
    TempDir dir;
    const PresetStore store(dir.path / "presets", dir.path / "support" / "default.kathospreset");
    CHECK(store.names().empty());   // folder does not exist yet

    CHECK(store.save("zeta", "a=1\n"));
    CHECK(store.save("Alpha", "a=2\n"));
    CHECK(store.save("beta", "a=3\n"));
    CHECK(store.names() == std::vector<std::string>{"Alpha", "beta", "zeta"});
    CHECK(store.load("beta").value() == "a=3\n");
    CHECK(store.exists("zeta"));

    CHECK(store.save("beta", "a=4\n"));   // overwrite
    CHECK(store.load("beta").value() == "a=4\n");

    CHECK(store.remove("zeta"));
    CHECK_FALSE(store.exists("zeta"));
    CHECK_FALSE(store.load("zeta").has_value());
    CHECK(store.names().size() == 2);

    // Other files in the folder are not presets.
    { std::ofstream(dir.path / "presets" / "notes.txt") << "x"; }
    CHECK(store.names().size() == 2);
}

TEST_CASE("Preset names cannot escape the folder") {
    CHECK(PresetStore::cleanName("  Warm / Dark  ") == "Warm - Dark");
    CHECK(PresetStore::cleanName("../../etc") == "-.-..-etc");
    CHECK(PresetStore::cleanName(".hidden") == "-hidden");
    CHECK(PresetStore::cleanName("   ").empty());
    CHECK(PresetStore::cleanName(std::string(300, 'x')).size() == 100);

    TempDir dir;
    const PresetStore store(dir.path / "presets", dir.path / "default.kathospreset");
    CHECK_FALSE(store.save("   ", "a=1\n"));
    CHECK(store.save("../escape", "a=1\n"));
    CHECK_FALSE(fs::exists(dir.path / "escape.kathospreset"));
    CHECK(store.names() == std::vector<std::string>{"-.-escape"});
}

TEST_CASE("Default settings for new instances") {
    TempDir dir;
    const PresetStore store(dir.path / "presets", dir.path / "support" / "default.kathospreset");
    CHECK_FALSE(store.hasDefault());
    CHECK_FALSE(store.loadDefault().has_value());
    CHECK(store.saveDefault("b=5\n"));
    CHECK(store.hasDefault());
    CHECK(store.loadDefault().value() == "b=5\n");
    CHECK(store.names().empty());   // not listed as a user preset
    CHECK(store.clearDefault());
    CHECK_FALSE(store.hasDefault());
}

TEST_CASE("Standard locations") {
    TempDir dir;
    const PresetStore store = PresetStore::inLibrary(dir.path, "Kathos Vectorscope");
    CHECK(store.presetDir() == dir.path / "Audio" / "Presets" / "Kathos" / "Kathos Vectorscope");
    CHECK_FALSE(fs::exists(store.presetDir()));   // nothing to copy, nothing created
}

TEST_CASE("P31 presets are copied to the Kathos folders once") {
    TempDir dir;
    const fs::path oldPresets = dir.path / "Audio" / "Presets" / "P31" / "P31 Scope";
    const fs::path oldSupport = dir.path / "Application Support" / "P31" / "P31 Scope";
    fs::create_directories(oldPresets);
    fs::create_directories(oldSupport);
    { std::ofstream(oldPresets / "Wide.p31preset") << "a=1\n"; }
    { std::ofstream(oldPresets / "notes.txt") << "x"; }
    { std::ofstream(oldSupport / "default.p31preset") << "b=2\n"; }

    const PresetStore store = PresetStore::inLibrary(dir.path, "Kathos Vectorscope");
    CHECK(store.names() == std::vector<std::string>{"Wide"});
    CHECK(store.load("Wide").value() == "a=1\n");
    CHECK(store.loadDefault().value() == "b=2\n");
    CHECK(fs::exists(oldPresets / "Wide.p31preset"));   // the old files stay

    // Once the Kathos folder exists, P31 is not read again.
    CHECK(store.remove("Wide"));
    { std::ofstream(oldPresets / "Late.p31preset") << "a=3\n"; }
    const PresetStore again = PresetStore::inLibrary(dir.path, "Kathos Vectorscope");
    CHECK(again.names().empty());
}

TEST_CASE("Each Kathos plugin reads its own P31 folder") {
    TempDir dir;
    const fs::path p31 = dir.path / "Audio" / "Presets" / "P31";
    for (const char* name : {"P31 Spectrum", "P31 Scope", "P31 Spectrogram", "P31 Meter", "P31 Suite"}) {
        fs::create_directories(p31 / name);
        std::ofstream(p31 / name / "Mine.p31preset") << name;
    }
    const std::pair<const char*, const char*> pairs[] = {
        {"Kathos Analyzer", "P31 Spectrum"}, {"Kathos Vectorscope", "P31 Scope"},
        {"Kathos Spectrogram", "P31 Spectrogram"}, {"Kathos Meter", "P31 Meter"}, {"Kathos Suite", "P31 Suite"}};
    for (const auto& [kathos, p31Name] : pairs) {
        CAPTURE(kathos);
        CHECK(PresetStore::inLibrary(dir.path, kathos).load("Mine").value() == p31Name);
    }
}
