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

#if defined(__unix__) || defined(__APPLE__)
#include <csignal>
#include <sys/resource.h>
#endif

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
    { std::ofstream(dir.path / "presets" / "notes.txt", std::ios::binary) << "x"; }
    CHECK(store.names().size() == 2);
}

// Windows refuses some of these as file names, and takes a path that is not
// marked as UTF-8 for one in the PC's old code page.
TEST_CASE("Presets of any name are found again") {
    TempDir dir;
    const PresetStore store(dir.path / "presets", dir.path / "default.kathospreset");
    for (const std::string name : {"Příliš žluťoučký kůň", "日本語 ♯♭", "What? \"This\" <one>|*", "CON", "com1.x", "a:b/c\\d", "dot."}) {
        CAPTURE(name);
        CHECK(store.save(name, "a=1\n"));
        CHECK(store.exists(name));
        CHECK(store.load(name).value_or("") == "a=1\n");
        CHECK(store.names() == std::vector<std::string>{PresetStore::cleanName(name)});
        CHECK(store.remove(name));
        CHECK(store.names().empty());
    }
}

#if defined(__unix__) || defined(__APPLE__)
namespace {

// While it lives no file can grow, as on a full disk.
struct FullDisk {
    rlimit before{};
    void (*handler)(int);
    FullDisk() : handler(std::signal(SIGXFSZ, SIG_IGN)) {
        getrlimit(RLIMIT_FSIZE, &before);
        rlimit none = before;
        none.rlim_cur = 0;
        setrlimit(RLIMIT_FSIZE, &none);
    }
    ~FullDisk() {
        setrlimit(RLIMIT_FSIZE, &before);
        std::signal(SIGXFSZ, handler);
    }
};

} // namespace

// A small text only reaches the disk when the file is closed. That error went
// unseen, and the empty file replaced the preset.
TEST_CASE("A failed save keeps the old preset and says so") {
    for (size_t size : {10u, 700u, 1500u, 6000u, 100000u}) {
        CAPTURE(size);
        TempDir dir;
        const PresetStore store(dir.path / "presets", dir.path / "default.kathospreset");
        REQUIRE(store.save("mine", "a=1\n"));
        REQUIRE(store.saveDefault("b=1\n"));
        bool saved = true, savedDefault = true;
        {
            const FullDisk full;
            saved = store.save("mine", std::string(size, 'x'));
            savedDefault = store.saveDefault(std::string(size, 'x'));
        }
        CHECK_FALSE(saved);
        CHECK_FALSE(savedDefault);
        CHECK(store.load("mine").value() == "a=1\n");
        CHECK(store.loadDefault().value() == "b=1\n");
        // Nothing half-written stays behind.
        size_t files = 0;
        for (const auto& entry : fs::recursive_directory_iterator(dir.path)) files += entry.is_regular_file();
        CHECK(files == 2);
        CHECK(store.save("mine", "a=2\n"));
        CHECK(store.load("mine").value() == "a=2\n");
    }
}
#endif

// Removing the temporary file used to hide that the preset was not replaced:
// so it went on a full APFS disk.
TEST_CASE("A preset that cannot be put in place is not reported as saved") {
    TempDir dir;
    const PresetStore store(dir.path / "presets", dir.path / "default.kathospreset");
    const fs::path taken = dir.path / "presets" / "mine.kathospreset";
    fs::create_directories(taken / "in the way");
    CHECK_FALSE(store.save("mine", "a=1\n"));
    CHECK(fs::is_directory(taken));
    CHECK_FALSE(fs::exists(dir.path / "presets" / "mine.kathospreset.tmp"));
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

// A name is cut at 100 bytes; cut inside a character it is no file name.
TEST_CASE("Long names in any script can be saved") {
    TempDir dir;
    const PresetStore store(dir.path / "presets", dir.path / "default.kathospreset");
    for (const std::string& letter : {std::string("\xC3\xAD"), std::string("\xE3\x81\x82"), std::string("\xF0\x9F\x8E\x9B")}) {
        for (size_t lead = 0; lead < 4; ++lead) {
            std::string name(lead, 'a');
            while (name.size() < 140) name += letter;
            CAPTURE(name);
            CHECK(PresetStore::cleanName(name).size() <= 100);
            CHECK(PresetStore::cleanName(name).size() > 96);
            CHECK(store.save(name, "a=1\n"));
            CHECK(store.load(name).has_value());
        }
    }
    // Nor does the cut leave a space at the end.
    CHECK(PresetStore::cleanName(std::string(99, 'x') + " yz") == std::string(99, 'x'));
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
    { std::ofstream(oldPresets / "Wide.p31preset", std::ios::binary) << "a=1\n"; }
    { std::ofstream(oldPresets / "notes.txt", std::ios::binary) << "x"; }
    { std::ofstream(oldSupport / "default.p31preset", std::ios::binary) << "b=2\n"; }

    const PresetStore store = PresetStore::inLibrary(dir.path, "Kathos Vectorscope");
    CHECK(store.names() == std::vector<std::string>{"Wide"});
    CHECK(store.load("Wide").value() == "a=1\n");
    CHECK(store.loadDefault().value() == "b=2\n");
    CHECK(fs::exists(oldPresets / "Wide.p31preset"));   // the old files stay

    // Once the Kathos folder exists, P31 is not read again.
    CHECK(store.remove("Wide"));
    { std::ofstream(oldPresets / "Late.p31preset", std::ios::binary) << "a=3\n"; }
    const PresetStore again = PresetStore::inLibrary(dir.path, "Kathos Vectorscope");
    CHECK(again.names().empty());
}

TEST_CASE("Each Kathos plugin reads its own P31 folder") {
    TempDir dir;
    const fs::path p31 = dir.path / "Audio" / "Presets" / "P31";
    for (const char* name : {"P31 Spectrum", "P31 Scope", "P31 Spectrogram", "P31 Meter", "P31 Suite"}) {
        fs::create_directories(p31 / name);
        std::ofstream(p31 / name / "Mine.p31preset", std::ios::binary) << name;
    }
    const std::pair<const char*, const char*> pairs[] = {
        {"Kathos Analyzer", "P31 Spectrum"}, {"Kathos Vectorscope", "P31 Scope"},
        {"Kathos Spectrogram", "P31 Spectrogram"}, {"Kathos Meter", "P31 Meter"}, {"Kathos Suite", "P31 Suite"}};
    for (const auto& [kathos, p31Name] : pairs) {
        CAPTURE(kathos);
        CHECK(PresetStore::inLibrary(dir.path, kathos).load("Mine").value() == p31Name);
    }
}
