//
//  StateCodec.cpp
//  kathos-core
//

#include "kathos/core/StateCodec.h"

#include <charconv>
#include <limits>
#include <utility>

namespace kathos {

namespace {
    bool validKey(std::string_view key) {
        if (key.empty()) return false;
        for (char c : key) {
            const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.';
            if (!ok) return false;
        }
        return true;
    }

    // Calls `line(key, rest)` for every "key=rest" line of `text`.
    template <class Fn>
    void forEachLine(std::string_view text, Fn&& line) {
        while (!text.empty()) {
            const size_t end = text.find('\n');
            const std::string_view l = text.substr(0, end);
            text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
            const size_t eq = l.find('=');
            if (eq != std::string_view::npos) line(l.substr(0, eq), l.substr(eq));
        }
    }

    bool escaped(unsigned char c) { return c < 0x20 || c == 0x7f || c == '%' || c == '"'; }

    int hexDigit(char c) {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        return -1;
    }

    // The text of a quoted value; false if it is not one or a %XX is broken.
    bool unquote(std::string_view value, std::string& out) {
        if (value.size() < 2 || value.front() != '"' || value.back() != '"') return false;
        value = value.substr(1, value.size() - 2);
        out.clear();
        for (size_t i = 0; i < value.size(); ++i) {
            if (value[i] == '"') return false;
            if (value[i] != '%') {
                out.push_back(value[i]);
                continue;
            }
            if (i + 2 >= value.size()) return false;   // %XX cut short
            const int hi = hexDigit(value[i + 1]), lo = hexDigit(value[i + 2]);
            if (hi < 0 || lo < 0) return false;
            out.push_back(static_cast<char>(hi * 16 + lo));
            i += 2;
        }
        return true;
    }

    template <class T>
    void readInto(const StateReader& r, std::string_view key, T& value) {
        int64_t v = 0;
        if (!r.get(key, v)) return;
        if (v < static_cast<int64_t>(std::numeric_limits<T>::min()) ||
            v > static_cast<int64_t>(std::numeric_limits<T>::max())) {
            return;
        }
        value = static_cast<T>(v);
    }
}

void StateWriter::put(std::string_view key, int64_t value) {
    if (!validKey(key)) return;
    _text.append(key);
    _text.push_back('=');
    _text.append(std::to_string(value));
    _text.push_back('\n');
}

void StateWriter::putString(std::string_view key, std::string_view value) {
    if (!validKey(key)) return;
    static constexpr char kHex[] = "0123456789ABCDEF";
    _text.append(key);
    _text.append("=\"");
    for (char c : value) {
        const auto u = static_cast<unsigned char>(c);
        if (escaped(u)) {
            _text.push_back('%');
            _text.push_back(kHex[u >> 4]);
            _text.push_back(kHex[u & 0xf]);
        } else {
            _text.push_back(c);
        }
    }
    _text.append("\"\n");
}

StateReader::StateReader(std::string_view text) {
    while (!text.empty()) {
        const size_t end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);

        const size_t eq = line.find('=');
        if (eq == std::string_view::npos) continue;
        const std::string_view key = line.substr(0, eq), value = line.substr(eq + 1);
        if (!validKey(key) || value.empty()) continue;
        if (std::string s; unquote(value, s)) {
            _strings[std::string(key)] = std::move(s);
            continue;
        }
        int64_t v = 0;
        const auto [ptr, ec] = std::from_chars(value.data(), value.data() + value.size(), v);
        if (ec != std::errc{} || ptr != value.data() + value.size()) continue;
        _values[std::string(key)] = v;
    }
}

bool StateReader::get(std::string_view key, int64_t& out) const {
    const auto it = _values.find(std::string(key));
    if (it == _values.end()) return false;
    out = it->second;
    return true;
}

bool StateReader::getString(std::string_view key, std::string& out) const {
    const auto it = _strings.find(std::string(key));
    if (it == _strings.end()) return false;
    out = it->second;
    return true;
}

std::string withKeyPrefix(std::string_view text, std::string_view prefix) {
    std::string out;
    forEachLine(text, [&](std::string_view key, std::string_view rest) {
        out.append(prefix).append(key).append(rest).push_back('\n');
    });
    return out;
}

std::string withoutKeyPrefix(std::string_view text, std::string_view prefix) {
    std::string out;
    forEachLine(text, [&](std::string_view key, std::string_view rest) {
        if (key.size() <= prefix.size() || key.substr(0, prefix.size()) != prefix) return;
        out.append(key.substr(prefix.size())).append(rest).push_back('\n');
    });
    return out;
}

void StateReader::operator()(std::string_view key, int& value) const { readInto(*this, key, value); }
void StateReader::operator()(std::string_view key, uint32_t& value) const { readInto(*this, key, value); }
void StateReader::operator()(std::string_view key, bool& value) const {
    int64_t v = 0;
    if (get(key, v) && (v == 0 || v == 1)) value = v == 1;
}

} // namespace kathos
