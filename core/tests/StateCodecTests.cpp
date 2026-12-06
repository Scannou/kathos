//
//  StateCodecTests.cpp
//  kathos-core-tests
//

#include <kathos/core/StateCodec.h>
#include <kathos/scope/ScopeSettings.h>
#include <kathos/spectrum/SpectrumSettings.h>

#include <doctest/doctest.h>

#include <set>
#include <string>

using namespace kathos;

namespace {

// Collects the keys a visitFields overload reports.
struct KeyCollector {
    std::set<std::string> keys;
    int count = 0;
    template <class T>
    void operator()(std::string_view key, T&) {
        keys.insert(std::string(key));
        ++count;
    }
};

// A settings value with every field changed from its default, by visiting
// each field and bumping it.
struct Bumper {
    int n = 0;
    void operator()(std::string_view, int& v) { v += 1 + (n++ % 3); }
    void operator()(std::string_view, bool& v) { v = !v; }
    void operator()(std::string_view, uint32_t& v) { v ^= 0x00102030u + static_cast<uint32_t>(n++); }
};

template <class S>
void checkRoundTrip() {
    S changed;
    Bumper bump;
    visitFields(changed, bump);
    const std::string text = encodeSettings(changed);
    S loaded;
    decodeSettings(text, loaded);
    CHECK(encodeSettings(loaded) == text);

    KeyCollector keys;
    visitFields(loaded, keys);
    CHECK(keys.count == static_cast<int>(keys.keys.size()));   // no duplicate keys
}

} // namespace

TEST_CASE("StateWriter writes key=value lines") {
    StateWriter w;
    w.put("a", 1);
    w.put("b.c_2", -40);
    w.put("Bad Key", 3);   // invalid keys are dropped
    CHECK(w.text() == "a=1\nb.c_2=-40\n");
}

TEST_CASE("StateReader parses what it can and skips the rest") {
    const StateReader r("a=1\r\nbroken\n=5\nb=x\nc=12abc\nd=-7\nlarge=4294967295\n\ne=9");
    int64_t v = 0;
    CHECK(r.get("a", v));
    CHECK(v == 1);
    CHECK(r.get("d", v));
    CHECK(v == -7);
    CHECK(r.get("e", v));
    CHECK(v == 9);
    CHECK_FALSE(r.has("b"));
    CHECK_FALSE(r.has("c"));
    CHECK_FALSE(r.has(""));

    int i = 3;
    r("large", i);   // out of int range: left alone
    CHECK(i == 3);
    uint32_t u = 0;
    r("large", u);
    CHECK(u == 4294967295u);
    bool b = false;
    r("d", b);       // not 0 / 1: left alone
    CHECK_FALSE(b);
    r("a", b);
    CHECK(b);
}

TEST_CASE("String values survive a round trip, escaped") {
    const std::string name = "RME-Audio: Babyface Pro (71967269) 100% \"x\"\nnext=1\t\xC3\xA9";
    StateWriter w;
    w.putString("dev.name", name);
    w.putString("empty", "");
    w.put("n", 5);
    CHECK(w.text() == "dev.name=\"RME-Audio: Babyface Pro (71967269) 100%25 %22x%22%0Anext=1%09\xC3\xA9\"\n"
                      "empty=\"\"\nn=5\n");

    const StateReader r(w.text());
    std::string out;
    CHECK(r.getString("dev.name", out));
    CHECK(out == name);
    CHECK(r.getString("empty", out));
    CHECK(out.empty());
    CHECK_FALSE(r.has("dev.name"));   // not an integer
    CHECK_FALSE(r.getString("n", out));
    CHECK_FALSE(r.has("next"));       // the escaped newline started no line
}

TEST_CASE("Broken string values are skipped") {
    const StateReader r("a=\"open\nb=\"bad%2\"\nc=\"bad%zz\"\nd=\"in\"side\"\ne=\"ok%41\"\n");
    std::string out;
    CHECK_FALSE(r.getString("a", out));
    CHECK_FALSE(r.getString("b", out));
    CHECK_FALSE(r.getString("c", out));
    CHECK_FALSE(r.getString("d", out));
    CHECK(r.getString("e", out));
    CHECK(out == "okA");
}

TEST_CASE("Key prefixes keep several settings apart in one text") {
    const std::string a = "fft_size=8192\nlight.grid=7\n", b = "fft_size=4096\n";
    const std::string both = withKeyPrefix(a, "spectrum.") + "other=1\n" + withKeyPrefix(b, "spectrogram.");
    CHECK(both == "spectrum.fft_size=8192\nspectrum.light.grid=7\nother=1\nspectrogram.fft_size=4096\n");
    CHECK(withoutKeyPrefix(both, "spectrum.") == a);
    CHECK(withoutKeyPrefix(both, "spectrogram.") == b);
    CHECK(withoutKeyPrefix(both, "scope.").empty());
    // Lines without a key and value are dropped, the last line needs no newline.
    CHECK(withKeyPrefix("broken\n\na=1", "p.") == "p.a=1\n");
    CHECK(withoutKeyPrefix("p.=3\np.a=1\r\n", "p.") == "a=1\r\n");
}

TEST_CASE("Scope settings survive a round trip with every field changed") {
    checkRoundTrip<scope::ScopeSettings>();
}

TEST_CASE("Spectrum settings survive a round trip with every field changed") {
    checkRoundTrip<spectrum::SpectrumSettings>();
}

TEST_CASE("Missing keys keep defaults, unknown keys are ignored") {
    spectrum::SpectrumSettings s;
    decodeSettings("fft_size=8192\nfrom_the_future=1\n", s);
    CHECK(s.fftSize == 8192);
    const spectrum::SpectrumSettings defaults;
    CHECK(s.rangeDb == defaults.rangeDb);
    CHECK(s.dark.bar == defaults.dark.bar);
}

TEST_CASE("Garbage state loads as sanitized defaults") {
    scope::ScopeSettings s;
    decodeSettings("persistence_ms=-99999\nstyle=42\nlight.trace=hello\n\x01\x02", s);
    const scope::ScopeSettings clean = s.sanitized();
    CHECK(clean.persistenceMs == scope::kMinPersistenceMs);
    CHECK(clean.style == scope::ScopeStyleGoniometer);
    CHECK(clean.light.trace == scope::ScopeSettings{}.light.trace);
}

TEST_CASE("Keys are stable") {
    // Renaming a key silently resets that setting in saved projects.
    KeyCollector scopeKeys, spectrumKeys;
    scope::ScopeSettings a;
    spectrum::SpectrumSettings b;
    visitFields(a, scopeKeys);
    visitFields(b, spectrumKeys);
    CHECK(scopeKeys.count == 34);      // + text_size
    CHECK(scopeKeys.keys.count("text_size") == 1);
    CHECK(spectrumKeys.count == 46);   // + release_db_s, led_glow_ms, show_db_unit, bars_smoothing_mode   // + show_legend, auto_gain, show_auto_tag, text_size, led_segments,
                                       //   peak_hold_forever
    CHECK(spectrumKeys.keys.count("text_size") == 1);
    CHECK(scopeKeys.keys.count("persistence_ms") == 1);
    CHECK(scopeKeys.keys.count("dark.band_high") == 1);
    CHECK(spectrumKeys.keys.count("peak_fall_db_s") == 1);
    CHECK(spectrumKeys.keys.count("light.grid") == 1);
    CHECK(spectrumKeys.keys.count("auto_gain") == 1);
    CHECK(spectrumKeys.keys.count("show_auto_tag") == 1);
}
