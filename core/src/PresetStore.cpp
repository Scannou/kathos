//
//  PresetStore.cpp
//  kathos-core
//

#include "kathos/core/PresetStore.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <system_error>

namespace fs = std::filesystem;

namespace kathos {

namespace {
    // Larger files are not presets.
    constexpr std::uintmax_t kMaxFileSize = 64 * 1024;

    std::optional<std::string> readFile(const fs::path& path) {
        std::error_code ec;
        const auto size = fs::file_size(path, ec);
        if (ec || size > kMaxFileSize) return std::nullopt;
        std::ifstream in(path, std::ios::binary);
        if (!in) return std::nullopt;
        std::ostringstream s;
        s << in.rdbuf();
        return s.str();
    }

    // Written to a temporary file first, so a failed write never leaves a
    // half-written preset behind.
    bool writeFile(const fs::path& path, std::string_view text) {
        std::error_code ec;
        fs::create_directories(path.parent_path(), ec);
        if (ec) return false;
        fs::path tmp = path;
        tmp += ".tmp";
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        // Only closing it writes a small text to the disk, and says if that failed.
        out.close();
        if (out) fs::rename(tmp, path, ec);
        if (out && !ec) return true;
        fs::remove(tmp, ec);
        return false;
    }

    // Copies the .p31preset files in `from` into `to` with the current
    // extension. Only once: nothing happens when `to` already exists.
    void copyLegacyPresets(const fs::path& from, const fs::path& to) {
        std::error_code ec;
        if (fs::exists(to, ec) || !fs::is_directory(from, ec)) return;
        fs::create_directories(to, ec);
        if (ec) return;
        for (fs::directory_iterator it(from, ec), end; !ec && it != end; it.increment(ec)) {
            const fs::path& p = it->path();
            std::error_code fileEc;
            if (p.extension() != ".p31preset" || !it->is_regular_file(fileEc)) continue;
            fs::path target = to / p.stem();
            target += PresetStore::kExtension;
            fs::copy_file(p, target, fs::copy_options::skip_existing, fileEc);
        }
    }

    std::string lower(std::string s) {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return s;
    }
}

PresetStore::PresetStore(fs::path presetDir, fs::path defaultFile)
    : _presetDir(std::move(presetDir)), _defaultFile(std::move(defaultFile)) {}

PresetStore PresetStore::forPlugin(std::string_view pluginName) {
    const char* home = std::getenv("HOME");
    if (!home) return PresetStore({}, {});
    return inLibrary(fs::path(home) / "Library", pluginName);
}

PresetStore PresetStore::inLibrary(const fs::path& library, std::string_view pluginName) {
    const std::string plugin = cleanName(pluginName);
    // The P31 folder of the same plugin: "Kathos Meter" was "P31 Meter",
    // and two plugins were renamed as well.
    std::string legacy = plugin;
    if (legacy == "Kathos Analyzer") legacy = "P31 Spectrum";
    else if (legacy == "Kathos Vectorscope") legacy = "P31 Scope";
    else if (legacy.rfind("Kathos ", 0) == 0) legacy.replace(0, 6, "P31");
    const fs::path presets = library / "Audio" / "Presets";
    const fs::path support = library / "Application Support";
    copyLegacyPresets(presets / "P31" / legacy, presets / "Kathos" / plugin);
    copyLegacyPresets(support / "P31" / legacy, support / "Kathos" / plugin);
    return PresetStore(presets / "Kathos" / plugin,
                       support / "Kathos" / plugin / (std::string("default") + kExtension));
}

std::string PresetStore::cleanName(std::string_view name) {
    std::string s;
    for (char c : name) {
        const auto u = static_cast<unsigned char>(c);
        if (c == '/' || c == ':' || c == '\\' || u < 0x20) s.push_back('-');
        else s.push_back(c);
    }
    const auto notSpace = [](unsigned char c) { return !std::isspace(c); };
    s.erase(s.begin(), std::find_if(s.begin(), s.end(), notSpace));
    if (s.size() > 100) {
        // Not inside a UTF-8 character: the file system refuses half of one.
        size_t end = 100;
        while (end > 0 && (static_cast<unsigned char>(s[end]) & 0xC0) == 0x80) --end;
        s.resize(end);
    }
    s.erase(std::find_if(s.rbegin(), s.rend(), notSpace).base(), s.end());
    while (!s.empty() && s.front() == '.') s.front() = '-';   // no hidden files
    return s;
}

fs::path PresetStore::fileFor(std::string_view name) const {
    return _presetDir / (cleanName(name) + kExtension);
}

std::vector<std::string> PresetStore::names() const {
    std::vector<std::string> out;
    std::error_code ec;
    if (_presetDir.empty()) return out;
    for (fs::directory_iterator it(_presetDir, ec), end; !ec && it != end; it.increment(ec)) {
        const fs::path& p = it->path();
        if (p.extension() != kExtension || !it->is_regular_file(ec)) continue;
        out.push_back(p.stem().string());
    }
    std::sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) { return lower(a) < lower(b); });
    return out;
}

std::optional<std::string> PresetStore::load(std::string_view name) const {
    if (cleanName(name).empty()) return std::nullopt;
    return readFile(fileFor(name));
}

bool PresetStore::save(std::string_view name, std::string_view text) const {
    if (cleanName(name).empty() || _presetDir.empty()) return false;
    return writeFile(fileFor(name), text);
}

bool PresetStore::remove(std::string_view name) const {
    if (cleanName(name).empty()) return false;
    std::error_code ec;
    return fs::remove(fileFor(name), ec);
}

bool PresetStore::exists(std::string_view name) const {
    if (cleanName(name).empty()) return false;
    std::error_code ec;
    return fs::is_regular_file(fileFor(name), ec);
}

std::optional<std::string> PresetStore::loadDefault() const { return readFile(_defaultFile); }

bool PresetStore::saveDefault(std::string_view text) const {
    return !_defaultFile.empty() && writeFile(_defaultFile, text);
}

bool PresetStore::clearDefault() const {
    std::error_code ec;
    fs::remove(_defaultFile, ec);
    return !ec;
}

bool PresetStore::hasDefault() const {
    std::error_code ec;
    return fs::is_regular_file(_defaultFile, ec);
}

} // namespace kathos
