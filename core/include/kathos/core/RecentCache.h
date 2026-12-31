//
//  RecentCache.h
//  kathos-core
//
//  Keeps what was made for a key while it goes on being asked for: for things
//  that take long to make and are mostly the same from one display frame to the
//  next, such as a laid out text. What was not asked for lately goes, without a
//  search for it: when the newer half is full, the older one is dropped and the
//  newer takes its place. One thread. Plain C++.
//

#pragma once

#include <cstddef>
#include <functional>
#include <unordered_map>
#include <utility>

namespace kathos {

template <class Key, class Value, class Hash = std::hash<Key>>
class RecentCache {
public:
    // At least `half` keys asked for last are kept, at most twice as many.
    explicit RecentCache(size_t half) : _half(half > 0 ? half : 1) {}

    // The value for `key`, made with make() unless it is kept. Stays valid until
    // the next call.
    template <class Make>
    const Value& get(const Key& key, Make&& make) {
        if (const auto found = _newer.find(key); found != _newer.end()) return found->second;
        if (_newer.size() >= _half) {
            _older = std::move(_newer);
            _newer = {};
        }
        if (const auto kept = _older.find(key); kept != _older.end()) {
            auto node = _older.extract(kept);
            return _newer.insert(std::move(node)).position->second;
        }
        return _newer.emplace(key, make()).first->second;
    }

    size_t size() const { return _newer.size() + _older.size(); }

private:
    size_t _half;
    std::unordered_map<Key, Value, Hash> _newer, _older;
};

} // namespace kathos
