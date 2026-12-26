#include <oblivone/parallel.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <limits>
#include <iterator>
#include <numeric>
#include <random>
#include <vector>

namespace {
int failures = 0;
void expect(bool ok, const char* name) {
    if (!ok) { std::printf("FAIL %s\n", name); ++failures; }
}

oblivone::parallel_options workers() {
    oblivone::parallel_options p;
    p.min_n = 0;
    p.threads = 4;
    return p;
}

void runs() {
    std::mt19937 gen(2077);
    for (int n : {511, 512, 513, 4096, 4097}) {
        for (int cut : {1, 2, n / 3, n / 2, n - 1}) {
            for (int dirs = 0; dirs < 4; ++dirs) {
                std::vector<int> a(n);
                for (int& v : a) v = int(gen() % 77);
                std::sort(a.begin(), a.begin() + cut);
                std::sort(a.begin() + cut, a.end());
                if (dirs & 1) std::reverse(a.begin(), a.begin() + cut);
                if (dirs & 2) std::reverse(a.begin() + cut, a.end());
                auto ref = a;
                std::sort(ref.begin(), ref.end());
                oblivone::sort(a);
                expect(a == ref, "monotone pairs with ties");
            }
            std::vector<int> a(n);
            std::iota(a.begin(), a.end(), 0);
            std::rotate(a.begin(), a.begin() + cut, a.end());
            const auto ok = oblivone::detail::finish_runs(a.data(), a.size(), std::less<int>{});
            expect(ok && std::is_sorted(a.begin(), a.end()), "rotation");
        }
    }
    std::vector<int> a(1024);
    std::iota(a.begin(), a.end(), 0);
    std::reverse(a.begin(), a.begin() + 320);
    std::swap(a[777], a[778]);
    const auto original = a;
    expect(!oblivone::detail::finish_runs(a.data(), a.size(), std::less<int>{}) &&
           a == original, "unsuccessful run detection makes no changes");

    struct item { int key, id; };
    std::vector<item> records(8193);
    for (int i = 0; i < int(records.size()); ++i)
        records[i] = {(i < 4096 ? i : 8192 - i) / 5, i};
    const auto before = records;
    auto key = [](const item& x) { return std::uint64_t(x.key); };
    oblivone::parallel_sort_by(records, key, {}, workers());
    std::vector<bool> seen(records.size());
    int prev = -1;
    for (auto x : records) {
        if (x.key < prev || x.id < 0 || std::size_t(x.id) >= seen.size() ||
            seen[x.id] || before[x.id].key != x.key) {
            expect(false, "record key and identity"); break;
        }
        seen[x.id] = true;
        prev = x.key;
    }
}

template<class T>
std::vector<std::uint64_t> bits(const std::vector<T>& v) {
    std::vector<std::uint64_t> raw(v.size(), 0);
    for (std::size_t i = 0; i < v.size(); ++i) std::memcpy(&raw[i], &v[i], sizeof(T));
    std::sort(raw.begin(), raw.end());
    return raw;
}

template<class T>
void verify(const std::vector<T>& input, const oblivone::options& opt = {}) {
    auto less = [](T x, T y) { return !std::isnan(x) && (std::isnan(y) || x < y); };
    const auto raw = bits(input);
    for (bool parallel : {false, true}) {
        auto a = input;
        if (parallel) oblivone::parallel_sort(a, opt, workers());
        else oblivone::sort(a, opt);
        expect(std::is_sorted(a.begin(), a.end(), less), "floating order");
        expect(bits(a) == raw, "floating payloads");
    }
}

template<class T>
void repeated() {
    using dictionary = oblivone::detail::repeated_values<T>;
    dictionary dict;
    std::mt19937 rng(8866);
    std::vector<T> a(8193);
    for (T& x : a) x = T(int(rng() % 10) - 5) / T(8);
    a[0] = T(0);
    const auto original = a;
    expect(dict.build(a.data(), a.size(), 256, 256), "dictionary sampled");
    typename dictionary::row counts{};
    expect(dict.count(a.data(), a.size(), counts) &&
           std::accumulate(std::begin(counts.counts), std::end(counts.counts), 0u) == a.size(), "complete counts");
    verify(a);
    expect(!dict.build(a.data(), a.size(), 2, 256), "sample collision");
    expect(!dict.build(a.data(), a.size(), 256, 0), "sampling disabled");
    for (T missing : {-T(0), T(1.0 / 1024), T(-1000), T(1000),
                      std::numeric_limits<T>::infinity(), std::numeric_limits<T>::quiet_NaN()}) {
        a = original;
        a.back() = missing;
        typename dictionary::row other{};
        expect(dict.build(a.data(), a.size(), 256, 256) &&
               dict.count(a.data(), a.size(), other) == std::isfinite(missing), "unsampled value");
        verify(a);
    }
    for (unsigned k : {1u, 16u, 17u, 64u}) {
        a = original;
        for (unsigned i = 0; i < k; ++i) a[i] = T(i + 1) / T(65536);
        typename dictionary::row test{};
        expect(dict.count(a.data(), a.size(), test) == (k <= 16), "bounded extra values");
        verify(a);
    }
    typename dictionary::row rows[3]{};
    for (auto& r : rows) r.used = r.extra.size();
    expect(!dict.reduce(rows, 3), "combined extras exceed capacity");
    a = original;
    a[20] = -T(0);
    a[7] = -std::numeric_limits<T>::infinity();
    a[3] = -std::numeric_limits<T>::quiet_NaN();
    verify(a);
    std::sort(a.begin(), a.end(), [](T x, T y) {
        return !std::isnan(x) && (std::isnan(y) || x < y);
    });
    std::rotate(a.begin(), a.begin() + 101, a.end());
    verify(a);

    for (int n : {4095, 4096, 4097, 65537}) {
        a.resize(n);
        for (T& x : a) x = (rng() % 200) ? T(-0.) : T(0.75);
        verify(a);
        oblivone::options opt;
        opt.sample_size = 0;
        verify(a, opt);
    }
    a = original;
    auto desc = [](T x) { return oblivone::key_of(-x); };
    oblivone::sort_by(a, desc);
    expect(std::is_sorted(a.begin(), a.end(), std::greater<T>{}) &&
           bits(a) == bits(original), "custom floating projection");
}
}

int main() {
    runs();
    repeated<float>();
    repeated<double>();
    return failures ? 1 : 0;
}
