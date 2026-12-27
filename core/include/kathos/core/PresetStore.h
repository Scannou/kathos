//
//  PresetStore.h
//  kathos-core
//
//  User presets of one plugin as text files (StateCodec format), plus the
//  settings new instances start with:
//
//    ~/Library/Audio/Presets/Kathos/<plugin>/<name>.kathospreset
//    ~/Library/Application Support/Kathos/<plugin>/default.kathospreset
//
//  and on Windows
//
//    %APPDATA%\Kathos\<plugin>\Presets\<name>.kathospreset
//    %APPDATA%\Kathos\<plugin>\default.kathospreset
//
//  Main thread only. Every call fails softly: a missing or unreadable folder
//  reads as no presets.
//
//  Before the rename to Kathos (0.2.3) the same files lived under P31/P31
//  <plugin>/ as .p31preset. forPlugin() copies them over the first time a
//  Kathos folder is used; the old files stay where they are.
//

#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace kathos {

class PresetStore {
public:
    static constexpr const char* kExtension = ".kathospreset";

    PresetStore(std::filesystem::path presetDir, std::filesystem::path defaultFile);
    // The standard locations for `pluginName`, as above.
    static PresetStore forPlugin(std::string_view pluginName);
    // The same under `library` (~/Library for forPlugin), with the P31
    // presets copied over if the Kathos folders do not exist yet.
    static PresetStore inLibrary(const std::filesystem::path& library, std::string_view pluginName);

    const std::filesystem::path& presetDir() const { return _presetDir; }

    // User preset names, sorted case-insensitively.
    std::vector<std::string> names() const;
    std::optional<std::string> load(std::string_view name) const;
    bool save(std::string_view name, std::string_view text) const;
    bool remove(std::string_view name) const;
    bool exists(std::string_view name) const;

    // A name usable as a file name: path separators, leading dots and what
    // else the system refuses replaced, trimmed, at most 100 characters. Empty
    // when nothing is left.
    static std::string cleanName(std::string_view name);

    // Settings for new instances.
    std::optional<std::string> loadDefault() const;
    bool saveDefault(std::string_view text) const;
    bool clearDefault() const;
    bool hasDefault() const;

private:
    std::filesystem::path fileFor(std::string_view name) const;

    std::filesystem::path _presetDir;
    std::filesystem::path _defaultFile;
};

} // namespace kathos
