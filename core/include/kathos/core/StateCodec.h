//
//  StateCodec.h
//  kathos-core
//
//  Settings as text, one "key=value" line per field. Values are integers,
//  or strings in double quotes (key="text", with %, ", newlines and other
//  control characters written as %XX). Used for the plugin state and for
//  preset files. Readers skip keys they do not know and keep defaults for
//  keys that are missing, so state written by an older or newer version
//  always loads (readers from before strings skip string lines).
//

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>

namespace kathos {

class StateWriter {
public:
    void put(std::string_view key, int64_t value);
    void putString(std::string_view key, std::string_view value);
    const std::string& text() const { return _text; }

    // Field visitor (see visitFields in the settings headers).
    void operator()(std::string_view key, int& value) { put(key, value); }
    void operator()(std::string_view key, bool& value) { put(key, value ? 1 : 0); }
    void operator()(std::string_view key, uint32_t& value) { put(key, value); }

private:
    std::string _text;
};

class StateReader {
public:
    // Lines that are not "key=integer" or "key=\"string\"" are ignored.
    explicit StateReader(std::string_view text);

    bool has(std::string_view key) const { return _values.count(std::string(key)) != 0; }
    // Leaves `out` alone when the key is missing.
    bool get(std::string_view key, int64_t& out) const;
    bool getString(std::string_view key, std::string& out) const;

    // Field visitor: values out of the type's range count as missing.
    void operator()(std::string_view key, int& value) const;
    void operator()(std::string_view key, bool& value) const;
    void operator()(std::string_view key, uint32_t& value) const;

private:
    std::unordered_map<std::string, int64_t> _values;
    std::unordered_map<std::string, std::string> _strings;
};

// Several settings in one text, each under its own key prefix:
// "fft_size=1" becomes "spectrum.fft_size=1" and back. Lines that are not
// "key=value" are dropped.
std::string withKeyPrefix(std::string_view text, std::string_view prefix);
// The lines of `text` whose key starts with `prefix`, without it.
std::string withoutKeyPrefix(std::string_view text, std::string_view prefix);

// Settings struct `S` with a visitFields(S&, visitor) overload, to and from text.
template <class S>
std::string encodeSettings(const S& settings) {
    S copy = settings;
    StateWriter w;
    visitFields(copy, w);
    return w.text();
}

// Settings types can fix up what older saved text left out by overloading
// this for their type (found by argument-dependent lookup).
template <class S>
void migrateDecoded(std::string_view, S&) {}

// Fields missing from `text` keep their value in `settings`.
template <class S>
void decodeSettings(std::string_view text, S& settings) {
    const StateReader r(text);
    visitFields(settings, r);
    migrateDecoded(text, settings);
}

} // namespace kathos
