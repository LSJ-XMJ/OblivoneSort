#include <oblivone/parallel.hpp>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <limits>
#include <random>
#include <vector>

namespace {
int failures = 0;
void check(bool ok, const char* name) {
    if (!ok) { std::printf("FAIL %s\n", name); ++failures; }
}

template<class T>
void check_indices() {
    using namespace oblivone::detail;
    std::vector<T> x = {(std::numeric_limits<T>::min)(), T(0),
                        T(1), (std::numeric_limits<T>::max)()};
    std::mt19937_64 gen(112);
    std::uniform_int_distribution<T> dist(x.front(), x.back());
    for (int i = 0; i < 4096; ++i) x.push_back(dist(gen));
    std::sort(x.begin(), x.end());
    const native_key key;
    for (auto n : {2u, 257u, 65536u, UINT32_MAX}) {
        const auto p = key_projection(measure_keys(x.data(), x.size(), key), n, n, 0);
        with_index<T>(p, key, [&](auto index) {
            std::size_t previous = 0;
            for (auto v : x) {
                const auto pos = index(v);
                const auto d = key(v) - key(x.front());
                check(pos == ((d * n) >> 32), "full-width fixed point");
                check(pos >= previous && pos < n, "monotone in bounds");
                previous = pos;
            }
        });
    }
}

template<class T>
void local_range(std::int64_t minimum, std::uint32_t span, std::size_t n) {
    std::mt19937 gen(761);
    std::vector<T> input(n);
    for (auto& x : input) x = static_cast<T>(minimum + std::int64_t(gen() % (span + 1)));
    input.front() = static_cast<T>(minimum);
    input.back() = static_cast<T>(minimum + span);
    auto ref = input;
    std::sort(ref.begin(), ref.end());
    oblivone::default_fallback fallback;
    oblivone::options opt;
    for (bool target : {false, true}) {
        for (auto buckets : {255u, 256u, 4096u}) {
            opt.bucket_limit = buckets;
            std::vector<T> a(n + 2, T(7)), other(n + 2, T(11));
            std::copy(input.begin(), input.end(), a.begin() + 1);
            std::vector<std::uint16_t> cache(n + 2, 0xffff);
            oblivone::detail::rank_range(a.data() + 1, other.data() + 1, target, n, 1,
                oblivone::detail::native_key{}, std::less<T>{}, fallback, opt, cache.data() + 1);
            const auto& out = target ? other : a;
            check(std::equal(ref.begin(), ref.end(), out.begin() + 1), "local result");
            check(a.front() == T(7) && a.back() == T(7) && other.front() == T(11) &&
                  other.back() == T(11) && cache.front() == 0xffff && cache.back() == 0xffff,
                  "local write bounds");
        }
    }
}

void mixed_groups() {
    std::mt19937 gen(9527);
    std::vector<double> input(65537);
    for (std::size_t i = 0; i < input.size(); ++i)
        input[i] = i % 3 ? double(gen()) : double(gen() % 100) * 1e-5;
    auto ref = input;
    std::sort(ref.begin(), ref.end());
    oblivone::thread_pool pool(4);
    oblivone::parallel_options par;
    par.pool = &pool;
    par.min_n = 0;
    par.threads = 4;
    for (auto cutoff : {0u, 1u, 2u, 3u, 22u, 64u}) {
        for (bool cached : {false, true}) {
            oblivone::options opt;
            opt.leaf_sort = cutoff;
            opt.cache_bucket_index = cached;
            auto a = input, b = input;
            oblivone::sort(a, opt);
            oblivone::parallel_sort(b, opt, par);
            check(a == ref && b == ref, "adjacent leaves separated by recursive groups");
        }
    }
}

void slots() {
    using namespace oblivone::detail;
    oblivone::options opt;
    check(range_slots<std::int32_t, native_key>(1000000, 0, opt) == 512, "root streams");
    check(range_slots<double, native_key>(10000000, 0, opt) == 1024, "large root");
    check(range_slots<double, native_key>(2050, 1, opt) == 2050, "dense local table");
    opt.bucket_limit = 257;
    check(range_slots<float, native_key>(2050, 1, opt) == 257, "local limit");
    opt.slot_load = 10;
    check(range_slots<float, native_key>(2050, 1, opt) == 205, "explicit load");
}
}

int main() {
    slots();
    check_indices<std::int32_t>();
    check_indices<std::uint32_t>();
    for (const auto span : {65535u, 65536u, 65537u, 0xffffffu, 0x1000000u}) {
        for (const auto n : {511u, 512u, 513u, 4097u}) {
            local_range<std::int32_t>(INT32_MIN, span, n);
            local_range<std::int32_t>(-321, span, n);
            local_range<std::int32_t>(std::int64_t(INT32_MAX) - span, span, n);
            local_range<std::uint32_t>(std::int64_t(UINT32_MAX) - span, span, n);
        }
    }
    mixed_groups();
    return failures ? 1 : 0;
}
