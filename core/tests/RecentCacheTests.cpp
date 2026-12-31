//
//  RecentCacheTests.cpp
//  kathos-core-tests
//

#include <doctest/doctest.h>
#include <kathos/core/RecentCache.h>

#include <string>

TEST_CASE("Recent cache: makes a value once while it is asked for") {
    kathos::RecentCache<int, std::string> cache(4);
    int made = 0;
    const auto get = [&](int key) {
        return cache.get(key, [&] { ++made; return std::to_string(key); });
    };
    CHECK(get(1) == "1");
    CHECK(get(1) == "1");
    CHECK(made == 1);

    // Asked for in between, it outlives any number of others.
    for (int i = 100; i < 200; ++i) {
        CHECK(get(i) == std::to_string(i));
        CHECK(get(1) == "1");
        CHECK(cache.size() <= 8);
    }
    CHECK(made == 101);

    // Not asked for, it goes.
    for (int i = 200; i < 208; ++i) get(i);
    made = 0;
    CHECK(get(1) == "1");
    CHECK(made == 1);
}

TEST_CASE("Recent cache: the last ones asked for are kept") {
    kathos::RecentCache<int, int> cache(4);
    int made = 0;
    const auto get = [&](int key) { return cache.get(key, [&] { ++made; return key * 2; }); };
    for (int i = 0; i < 50; ++i) get(i);
    made = 0;
    for (int i = 49; i > 45; --i) CHECK(get(i) == i * 2);
    CHECK(made == 0);
}
